/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Exercise the built-in BIOS through its public MIPS call vectors, with generated
 * code and disposable cards. No commercial BIOS or game is needed.
 */
#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>
#include "psx.h"
#include "disc.h"
#include <unistd.h>

#define CHECK(c, msg) do { if (!(c)) { fprintf(stderr, "FAIL: %s\n", msg); exit(1); } checks++; } while (0)
static unsigned checks;
static const uint32_t entry = 0x80010000, mailbox = 0x001ef000, dataAt = 0x001d0000;
static bool cutFinalWrite;

static int call(struct Psx* p, unsigned table, unsigned function, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
	uint32_t zero = 0;
	memcpy(p->ram + mailbox + 4, &zero, 4);
	p->cpu.pc = table;
	p->cpu.next = table + 4;
	p->cpu.r[9] = function;
	p->cpu.r[4] = a; p->cpu.r[5] = b; p->cpu.r[6] = c; p->cpu.r[7] = d;
	p->cpu.r[31] = entry;
	p->cpu.branched = p->cpu.inDelay = false;
	p->cpu.ldReg = 34;
	int64_t until = p->cycles + CPU_HZ * 5;
	while (p->cycles < until) {
		cpuRun(p, p->cycles + 128);
		if (cutFinalWrite && p->sio.card[0].command == 'W' && p->sio.card[0].address == 63 && p->sio.card[0].phase >= 2048 && p->sio.card[0].phase < 2176) {
			p->sio.card[0].present = false;
			cutFinalWrite = false;
		}
		uint32_t marker;
		memcpy(&marker, p->ram + mailbox + 4, 4);
		if (marker == 0xaced0000 && (p->cpu.pc == entry + 16 || p->cpu.pc == entry + 20)) {
			int result;
			memcpy(&result, p->ram + mailbox, 4);
			return result;
		}
	}
	fprintf(stderr, "TIMEOUT: %02x:%02x pc=%08x sr=%08x\n", table, function, p->cpu.pc, p->cpu.sr);
	exit(1);
}

static struct Psx* create(void) {
	struct Psx* p = psxCreate();
	CHECK(p, "create emulator");
	psxOpenBios(p);
	sioFormatCard(&p->sio.card[0]);
	sioFormatCard(&p->sio.card[1]);
	psxReset(p);
	uint8_t exe[0x818] = "PS-X EXE";
	uint32_t address = entry, length = 24, stack = 0x801ff000;
	memcpy(exe + 0x10, &address, 4); memcpy(exe + 0x18, &address, 4);
	memcpy(exe + 0x1c, &length, 4); memcpy(exe + 0x30, &stack, 4);
	uint32_t code[] = {
		0x3c08801f,  /* lui t0,0x801f */
		0xad02f000,  /* sw v0,-0x1000(t0) */
		0x3c0aaced,  /* lui t2,0xaced */
		0xad0af004,  /* sw t2,-0x0ffc(t0) */
		0x08004004,  /* j 0x80010010 */
		0,
	};
	memcpy(exe + 0x800, code, sizeof code);
	p->exe = exe; p->exeSize = sizeof exe;
	for (int i = 0; i < 120; i++) {
		psxRunFrame(p);
		if (!p->exe) break;
	}
	CHECK(!p->exe, "boot generated executable through open BIOS");
	/* Wait until the trampoline is outside an interrupt handler. */
	for (int i = 0; i < 100000 && p->cpu.pc != entry + 16 && p->cpu.pc != entry + 20; i++) cpuRun(p, p->cycles + 128);
	return p;
}

static uint32_t string(struct Psx* p, const char* s) {
	strcpy((char*) p->ram + dataAt, s);
	return 0x80000000 | dataAt;
}


static void idle(struct Psx* p, int frames) {
	for (int i = 0; i < frames; i++) psxRunFrame(p);
	int64_t until = p->cycles + CPU_HZ;
	while (p->cpu.pc != entry + 16 && p->cpu.pc != entry + 20 && p->cycles < until) cpuRun(p, p->cycles + 128);
	CHECK(p->cpu.pc == entry + 16 || p->cpu.pc == entry + 20, "return to generated idle loop after interrupts");
}

static uint32_t event(struct Psx* p, uint32_t cls, uint32_t spec) {
	uint32_t e = call(p, 0xb0, 8, cls, spec, 0x2000, 0);
	CHECK(e != UINT32_MAX, "open card event");
	CHECK(call(p, 0xb0, 0xc, e, 0, 0, 0), "enable card event");
	return e;
}

static void start(struct Psx* p) {
	call(p, 0xb0, 0x4a, 0, 0, 0, 0);
	call(p, 0xb0, 0x4b, 0, 0, 0, 0);
}

static int testEvent(struct Psx* p, uint32_t e) { return call(p, 0xb0, 0xb, e, 0, 0, 0); }

static void formatting(struct Psx* p) {
	for (int port = 0; port < 2; port++) {
		for (int fill = 0; fill <= 255; fill += 255) {
			memset(p->sio.card[port].data, fill, 131072);
			CHECK(call(p, 0xb0, 0x41, string(p, port ? "bu10:" : "bu00:"), 0, 0, 0) == 1, "format blank card returns success");
			uint8_t* bytes = p->sio.card[port].data;
			CHECK(bytes[0] == 'M' && bytes[1] == 'C' && bytes[127] == 14, "format writes MC header and checksum");
			CHECK(!memcmp(bytes, bytes + 63 * 128, 128), "format writes header copy to sector 63");
			for (int frame = 1; frame <= 35; frame++) {
				uint8_t* b = bytes + frame * 128;
				uint8_t sum = 0;
				for (int j = 0; j < 127; j++) sum ^= b[j];
				CHECK(sum == b[127], "format writes valid metadata checksums");
				if (frame <= 15) CHECK(b[0] == 0xa0 && b[8] == 255 && b[9] == 255, "format creates fifteen free blocks");
				else CHECK(b[0] == 255 && b[1] == 255 && b[2] == 255 && b[3] == 255, "format clears broken-sector mappings");
			}
			CHECK(bytes[8192] == fill && bytes[131071] == fill, "format leaves file data sectors untouched");
		}
	}
}

static void failure(struct Psx* p) {
	memset(p->sio.card[0].data, 0xa5, 131072);
	cutFinalWrite = true;
	CHECK(call(p, 0xb0, 0x41, string(p, "bu00:"), 0, 0, 0) == 0, "format fails when card is removed before final write");
	CHECK(!cutFinalWrite, "fault injection reached final format write");
	p->sio.card[1].present = false;
	CHECK(call(p, 0xb0, 0x41, string(p, "bu10:"), 0, 0, 0) == 0, "format fails on absent card");
}

static void transfers(struct Psx* p) {
	start(p);
	int fd = call(p, 0xb0, 0x32, string(p, "bu00:BASCUS-00000TEST"), (2 << 16) | 0x202, 0, 0);
	CHECK(fd >= 0, "create a two-block save file");
	uint32_t ptr = 0x80000000 | (dataAt + 128);
	for (int i = 0; i < 16384; i++) p->ram[dataAt + 128 + i] = (uint8_t) (i * 7 + i / 128);
	CHECK(call(p, 0xb0, 0x35, fd, ptr, 16384, 0) == 16384, "synchronous write crosses file block boundary");
	CHECK(call(p, 0xb0, 0x33, fd, 0, 0, 0) == 0, "seek to file start");
	memset(p->ram + dataAt + 128, 0, 16384);
	CHECK(call(p, 0xb0, 0x34, fd, ptr, 16384, 0) == 16384, "synchronous read crosses file block boundary");
	for (int i = 0; i < 16384; i++) CHECK(p->ram[dataAt + 128 + i] == (uint8_t) (i * 7 + i / 128), "save data round trips");
	call(p, 0xb0, 0x36, fd, 0, 0, 0);
	fd = call(p, 0xb0, 0x32, string(p, "bu00:BASCUS-00000TEST"), 0x8003, 0, 0);
	CHECK(fd >= 0, "reopen save asynchronously");
	uint32_t sw = event(p, 0xf4000001, 4), file = event(p, fd, 4);
	memset(p->ram + dataAt + 128, 0x7b, 256);
	CHECK(call(p, 0xb0, 0x35, fd, ptr, 256, 0) == 0, "asynchronous write returns zero when queued");
	CHECK(!testEvent(p, sw) && !testEvent(p, file), "asynchronous write does not complete before sector IRQs");
	CHECK(call(p, 0xb0, 0x36, fd, 0, 0, 0) == -1, "cannot recycle file handle during pending save");
	idle(p, 8);
	CHECK(testEvent(p, sw) == 1 && testEvent(p, file) == 1, "asynchronous write delivers software and file events");
	CHECK(call(p, 0xb0, 0x33, fd, 0, 0, 0) == 0, "seek async file to start");
	memset(p->ram + dataAt + 128, 0, 256);
	CHECK(call(p, 0xb0, 0x34, fd, ptr, 256, 0) == 0, "asynchronous read returns zero when queued");
	idle(p, 8);
	CHECK(testEvent(p, sw) == 1 && testEvent(p, file) == 1, "asynchronous read delivers both events");
	for (int i = 0; i < 256; i++) CHECK(p->ram[dataAt + 128 + i] == 0x7b, "asynchronous data round trips");
	CHECK(call(p, 0xb0, 0x34, fd, ptr, 0, 0) == 0, "zero-length asynchronous read succeeds");
	CHECK(testEvent(p, sw) == 1, "zero-length read delivers software completion");
	uint32_t error = event(p, 0xf4000001, 0x100);
	CHECK(call(p, 0xb0, 0x34, fd, ptr, 128, 0) == 0, "queue read before card removal");
	p->sio.card[0].present = false;
	idle(p, 4);
	CHECK(testEvent(p, error) == 1 && !testEvent(p, sw) && !testEvent(p, file), "card removal reports timeout without false success");
}

static void checksum(struct Psx* p) {
	/* Keep the MC signature while corrupting a directory checksum. */
	p->sio.card[0].data[128 + 127] ^= 1;
	CHECK(call(p, 0xb0, 0x32, string(p, "bu00:BASCUS-00000TEST"), 0x10200, 0, 0) == -1, "corrupt directory is rejected before allocation");
}

static void renameAcrossCards(struct Psx* p) {
	CHECK(call(p, 0xb0, 0x32, string(p, "bu00:BASCUS-00000TEST"), 0x10200, 0, 0) >= 0, "create file for rename test");
	uint32_t old = string(p, "bu00:BASCUS-00000TEST"), to = 0x80000000 | (dataAt + 128);
	strcpy((char*) p->ram + dataAt + 128, "bu10:BASCUS-00000OTHER");
	CHECK(call(p, 0xb0, 0x44, old, to, 0, 0) == 0, "rename cannot move a file across cards");
}


static void loading(struct Psx* p) {
	start(p);
	p->sio.card[0].fresh = p->sio.card[1].fresh = false;
	uint32_t sw = event(p, 0xf4000001, 4);
	CHECK(call(p, 0xa0, 0xac, 0, 0, 0, 0) == 1, "queue directory load on slot 1");
	CHECK(call(p, 0xa0, 0xab, 0, 0, 0, 0) == 0, "busy directory rejects overlapping info call");
	CHECK(call(p, 0xb0, 0x41, string(p, "bu00:"), 0, 0, 0) == 0, "busy directory rejects formatting");
	idle(p, 10);
	CHECK(call(p, 0xa0, 0xac, 0x10, 0, 0, 0) == 1, "queue independent directory load on slot 2");
	int completions = 0;
	for (int i = 0; i < 90; i++) { idle(p, 1); completions += testEvent(p, sw); }
	CHECK(completions == 2, "both staggered directory loads deliver completion");
	CHECK(call(p, 0xa0, 0xab, 0, 0, 0, 0) == 1, "slot 1 released after directory completion");
	idle(p, 4);
	CHECK(testEvent(p, sw), "info call still completes after directory load");
	CHECK(call(p, 0xb0, 0x4e, 0, 1024, 0x80000000 | dataAt, 0) == 0, "reject sector beyond 128 KB card");
}

static void allocation(struct Psx* p) {
	CHECK(call(p, 0xb0, 0x32, string(p, "bu00:TOOBIG"), 0x100200, 0, 0) == -1, "reject allocation larger than fifteen blocks");
	CHECK(call(p, 0xb0, 0x32, string(p, "bu00:SIGNED"), 0xffff0200, 0, 0) == -1, "reject signed high-word allocation without stack indexing");
	int fd = call(p, 0xb0, 0x32, string(p, "bu00:SMALL"), 0x10200, 0, 0);
	CHECK(fd >= 0, "valid creation still works after invalid allocation");
	call(p, 0xb0, 0x36, fd, 0, 0, 0);
	uint32_t out = 0x80000000 | (dataAt + 128);
	CHECK(call(p, 0xb0, 0x42, string(p, "bu00:*"), out, 0, 0) == (int) out, "find newly created file");
	uint32_t lba;
	memcpy(&lba, p->ram + dataAt + 128 + 32, 4);
	CHECK(lba == 64, "directory listing returns physical sector LBA");
}

static void damagedChain(struct Psx* p) {
	uint8_t* f = p->sio.card[0].data + 128;
	memset(f, 0, 128); f[0] = 0x51; f[5] = 0x20;
	strcpy((char*) f + 10, "LOOP");
	for (int i = 0; i < 127; i++) f[127] ^= f[i];
	CHECK(call(p, 0xb0, 0x45, string(p, "bu00:LOOP"), 0, 0, 0) == 0, "reject self-referencing erase chain without hanging");
	CHECK(f[0] == 0x51, "bad erase chain leaves allocation untouched");
}


static void cdReads(struct Psx* p) {
	char folder[] = "/tmp/armpsx-bios-cd-XXXXXX";
	CHECK(mkdtemp(folder), "create generated disc folder");
	char bin[256], cue[256];
	snprintf(bin, sizeof bin, "%s/test.bin", folder);
	snprintf(cue, sizeof cue, "%s/test.cue", folder);
	FILE* f = fopen(bin, "wb"); CHECK(f, "create generated disc");
	uint8_t bytes[2048];
	for (uint32_t sector = 0; sector < 450; sector++) {
		memcpy(bytes, &sector, 4);
		for (unsigned i = 4; i < sizeof bytes; i++) bytes[i] = (uint8_t) (sector + i);
		CHECK(fwrite(bytes, 1, sizeof bytes, f) == sizeof bytes, "write generated disc sector");
	}
	fclose(f); f = fopen(cue, "w"); CHECK(f, "create generated cue");
	fputs("FILE \"test.bin\" BINARY\n TRACK 01 MODE1/2048\n INDEX 01 00:00:00\n", f); fclose(f);
	struct Disc* disc = discOpen(cue); CHECK(disc, "open generated disc");
	p->disc = disc; p->cdReadSpeed = 16; p->cdSeekSpeed = 0;
	cdromSetDisc(p, disc, false); idle(p, 80);
	CHECK(call(p, 0xa0, 0xa5, 8, 20, 0x80000000 | dataAt, 0) == 8, "open BIOS reads multiple sectors at 16x with Instant seeking");
	for (unsigned sector = 20; sector < 28; sector++) {
		uint8_t* got = p->ram + dataAt + (sector - 20) * 2048;
		uint32_t number; memcpy(&number, got, 4);
		CHECK(number == sector, "BIOS byte FIFO reads retain sector order under acceleration");
		for (unsigned i = 4; i < sizeof bytes; i++) CHECK(got[i] == (uint8_t) (sector + i), "BIOS accelerated read preserves every payload byte");
	}
	CHECK(call(p, 0xa0, 0xa5, 128, 20, 0x80100000, 0) == 128, "large accelerated BIOS read completes");
	for (unsigned sector = 20; sector < 148; sector++) {
		uint8_t* got = p->ram + 0x100000 + (sector - 20) * 2048;
		uint32_t number; memcpy(&number, got, 4);
		if (number != sector) fprintf(stderr, "sector %u returned %u\n", sector, number);
		CHECK(number == sector, "large accelerated read retains sector order");
		for (unsigned i = 4; i < sizeof bytes; i++) CHECK(got[i] == (uint8_t) (sector + i), "large accelerated read retains data");
	}
	const unsigned locations[] = { 16, 42, 15, 128, 20, 449 };
	for (unsigned at = 0; at < sizeof locations / sizeof *locations; at++) {
		unsigned target = locations[at];
		CHECK(call(p, 0xa0, 0xa5, 1, target, 0x80000000 | dataAt, 0) == 1, "repeated single-sector reads finish Pause before the next command");
		uint32_t number; memcpy(&number, p->ram + dataAt, 4);
		CHECK(number == target, "repeated seek/read/pause retains requested sector");
	}
	cdromSetDisc(p, NULL, true); p->disc = NULL; discClose(disc);
	unlink(bin); unlink(cue); rmdir(folder);
}

int main(int argc, char** argv) {
	static const struct { const char* name; void (*run)(struct Psx*); } cases[] = {
		{ "format", formatting }, { "failure", failure }, { "transfer", transfers },
		{ "checksum", checksum }, { "rename", renameAcrossCards }, { "load", loading },
		{ "allocation", allocation }, { "chain", damagedChain }, { "cdread", cdReads },
	};
	bool matched = false;
	for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++) {
		if (argc > 1 && strcmp(argv[1], cases[i].name)) continue;
		matched = true;
		struct Psx* p = create();
		cases[i].run(p);
		gpuFree(p);
		spuFree(p);
		jitFree(p);
		psxDestroy(p);
		printf("PASS: %s\n", cases[i].name);
	}
	if (!matched) { fprintf(stderr, "Unknown case\n"); return 2; }
	printf("PASS: open BIOS memory cards (%u assertions)\n", checks);
	return 0;
}
