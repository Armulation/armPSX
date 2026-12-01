/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The memory cards as devices bu00: and bu10:, and the card calls libraries make (_card_info,
 * _card_load). The card's format is the console's: a header sector, 15 directory frames, 20 broken
 * sector entries, then 15 blocks of 64 sectors. Which events each call delivers follows PCSX-Redux's
 * OpenBIOS (MIT, Copyright (c) 2019-2026 PCSX-Redux authors). */

#include "kernel.h"

enum { EVENT_HWCARD = 0xf0000011, EVENT_SWCARD = 0xf4000001 };

struct Frame {
	uint32_t state;  // 0x51 first block, 0x52 middle, 0x53 last, 0xa0 free (0xa1-0xa3 deleted)
	int32_t size;
	int16_t next;
	char name[22];
	uint8_t pad[0x7f - 32];
	uint8_t check;
};

_Static_assert(sizeof(struct Frame) == 128, "a directory frame is a sector");

int cardTransfer(int port, int device, int op, int sector, uint8_t* buffer, uint8_t* flag);

static struct Frame dir[2][15];
static bool dirRead[2];  // the directory above is the card's (until a new card or an error)
static int buOperation[2];  // 1 info, 2 read, 3 write, 4 directory, 0 none
static struct {
	struct File* file;
	uint8_t* data;
	int remaining;
} transfer[2];
static uint32_t loadSpec[2];
static int loadFrames[2];
static int autoFormat;
static uint8_t buffer[2][128];

static int portOf(int device) {
	return (device < 0 ? device + 15 : device) >> 4 & 1;
}

static void checksum(uint8_t* s) {
	uint8_t c = 0;
	for (int i = 0; i < 127; i++) c ^= s[i];
	s[127] = c;
}

// A sector moved with interrupts off (the vertical blank's pad reads would cut into it), ending with
// the card's own event as each low-level transfer does.
static bool sectorMove(int device, int op, int sector, uint8_t* data) {
	uint8_t flag;
	uint32_t sr = interruptsOff();
	bool ok = false;
	for (int tries = 0; tries < 3 && !ok; tries++) ok = cardTransfer(portOf(device), device, op, sector, data, &flag) > 0;
	interruptsBack(sr);
	deliverEvent(EVENT_HWCARD, ok ? 0x0004 : 0x8000);
	return ok;
}

static bool sectorRead(int device, int sector, uint8_t* to) {
	return sectorMove(device, 2, sector, to);
}

static bool sectorWrite(int device, int sector, uint8_t* from) {
	return sectorMove(device, 4, sector, from);
}

static bool checksumValid(const uint8_t* b) {
	uint8_t sum = 0;
	for (int i = 0; i < 127; i++) sum ^= b[i];
	return sum == b[127];
}

// Reject damaged metadata before it can be used to allocate or overwrite save blocks.
static bool loadDirectory(int device) {
	int port = portOf(device);
	uint8_t* b = buffer[port];
	dirRead[port] = false;
	if (!sectorRead(device, 0, b) || b[0] != 'M' || b[1] != 'C') return false;
	for (int i = 0; i < 15; i++) {
		if (!sectorRead(device, i + 1, (uint8_t*) &dir[port][i]) || !checksumValid((uint8_t*) &dir[port][i])) return false;
	}
	dirRead[port] = true;
	return true;
}

static bool format(int device) __attribute__((section(".romtext.card"), long_call));

// The card checked (its first sector) and its directory read when it isn't yet.
static bool checkCard(int device) {
	int port = portOf(device);
	uint8_t* b = buffer[port];
	if (!sectorRead(device, 0, b)) {
		dirRead[port] = false;
		return false;
	}
	if (b[0] != 'M' || b[1] != 'C') {
		dirRead[port] = false;
		if (!autoFormat || !format(device)) return false;
	}
	return dirRead[port] || loadDirectory(device);
}

static bool saveFrame(int device, int index) {
	struct Frame* f = &dir[portOf(device)][index];
	checksum((uint8_t*) f);
	return sectorWrite(device, index + 1, (uint8_t*) f);
}

static bool format(int device) {
	int port = portOf(device);
	dirRead[port] = false;
	uint8_t* b = buffer[port];
	memset(b, 0, 128);
	b[0] = 'M';
	b[1] = 'C';
	checksum(b);
	if (!sectorWrite(device, 0, b)) return false;
	for (int i = 0; i < 15; i++) {
		memset(&dir[port][i], 0, sizeof dir[port][i]);
		dir[port][i].state = 0xa0;
		dir[port][i].next = -1;
		if (!saveFrame(device, i)) return false;
	}
	memset(b, 0, 128);
	b[0] = b[1] = b[2] = b[3] = 0xff;
	checksum(b);
	for (int i = 0; i < 20; i++) {
		if (!sectorWrite(device, i + 16, b)) return false;
	}
	// Sector 63 is the write-test copy of the header, not the last broken-sector entry.
	memset(b, 0, 128);
	b[0] = 'M';
	b[1] = 'C';
	checksum(b);
	if (!sectorWrite(device, 63, b)) return false;
	dirRead[port] = true;
	return true;
}

// ---- Low-level completions (A0 A7h-AAh): a card call the unit made ends with its event

static void unitEnd(int port, uint32_t spec) {
	if (spec != 0x0004) {
		dirRead[port] = false;
		if (transfer[port].file) transfer[port].file->error = EBUSY;
	}
	transfer[port].file = NULL;
	loadFrames[port] = 0;
	buOperation[port] = 0;
	deliverEvent(EVENT_SWCARD, spec);
}

static void fileSectorDone(int port);

void cardDone(void) {
	int port = portOf(cardLastPort());
	if (buOperation[port] == 2 || buOperation[port] == 3) fileSectorDone(port);
	else if (buOperation[port] == 1) unitEnd(port, 0x0004);
}

void cardFailed(void) {
	int port = portOf(cardLastPort());
	if (buOperation[port]) unitEnd(port, 0x8000);
}

void cardTimeout(void) {
	int port = portOf(cardLastPort());
	if (buOperation[port]) unitEnd(port, 0x0100);
}

void cardNewError(void) {
	int port = portOf(cardLastPort());
	dirRead[port] = false;
	if (buOperation[port]) unitEnd(port, 0x2000);
}

void cardError(void) {
	cardFailed();
}

static void resetCardEvents(void) {
	undeliverEvent(EVENT_SWCARD, 0x0004);
	undeliverEvent(EVENT_SWCARD, 0x8000);
	undeliverEvent(EVENT_SWCARD, 0x2000);
	undeliverEvent(EVENT_SWCARD, 0x0100);
}

int cardInfo(int device) {
	int port = portOf(device);
	if (buOperation[port]) return 0;
	buOperation[port] = 1;
	int r = cardInfoInternal(device);
	if (!r) buOperation[port] = 0;
	return r != 0;
}

// _card_load: the directory read again; its event when done (a card not formatted, the new card's). A
// card read whole comes back when retail consoles finish reading its sectors 0-35, two frames each.
static volatile uint32_t ticks;

void cardTick(void) {
	ticks++;
	for (int port = 0; port < 2; port++) {
		if (loadFrames[port] && !--loadFrames[port]) unitEnd(port, loadSpec[port]);
	}
}

int cardLoad(int device) {
	int port = portOf(device);
	if (buOperation[port]) return 0;
	resetCardEvents();
	uint8_t* b = buffer[port];
	if (!sectorRead(device, 0, b)) {
		deliverEvent(EVENT_SWCARD, 0x0100);
		return 1;
	}
	if (b[0] != 'M' || b[1] != 'C') {
		if (!autoFormat || !format(device)) {
			deliverEvent(EVENT_SWCARD, 0x2000);
			return 1;
		}
	}
	loadSpec[port] = loadDirectory(device) ? 0x0004 : 0x8000;
	buOperation[port] = 4;
	loadFrames[port] = 74;
	return 1;
}

int cardAutoFormat(int value) {
	int old = autoFormat;
	autoFormat = value;
	return old;
}

static int findMode;

int cardSetFindMode(int mode) {
	int old = findMode;
	findMode = mode;
	return old;
}

int cardGetFindMode(void) {
	return findMode;
}

// ---- The device

static int findFile(int port, const char* name) {
	for (int i = 0; i < 15; i++) {
		if (dir[port][i].state == 0x51 && !strncmp(dir[port][i].name, name, 20)) return i;
	}
	return -1;
}

// The card sector of byte offset in the file starting at block first.
static int sectorOf(int port, int first, uint32_t offset) {
	int block = first;
	for (uint32_t n = offset / 8192; n && block >= 0 && block < 15; n--) block = dir[port][block].next;
	if (block < 0 || block >= 15) return -1;
	return (block + 1) * 64 + (int) ((offset % 8192) / 128);
}

static int __attribute__((section(".romtext.card"))) busOpen(struct File* f, const char* name, int mode) {
	int port = portOf((int) f->deviceId);
	if (buOperation[port] || !checkCard((int) f->deviceId)) {
		f->error = EBUSY;
		return -1;
	}
	int found = findFile(port, name);
	if (mode & FILE_CREATE) {
		if (found >= 0) {
			f->error = EEXIST;
			return -1;
		}
		unsigned blocks = (unsigned) mode >> 16;
		if (!blocks) blocks = 1;
		if (blocks > 15) { f->error = ENOSPC; return -1; }
		int free[15], n = 0;
		for (int i = 0; i < 15 && (unsigned) n < blocks; i++) {
			if ((dir[port][i].state & 0xf0) == 0xa0) free[n++] = i;
		}
		if ((unsigned) n < blocks) {
			f->error = ENOSPC;
			return -1;
		}
		for (unsigned i = 0; i < blocks; i++) {
			struct Frame* e = &dir[port][free[i]];
			memset(e, 0, sizeof *e);
			e->state = i == 0 ? 0x51 : i == blocks - 1 ? 0x53 : 0x52;
			e->next = (int16_t) (i == blocks - 1 ? -1 : free[i + 1]);
			if (i == 0) {
				e->size = blocks * 8192;
				strncpy(e->name, name, 20);
			}
			if (!saveFrame((int) f->deviceId, free[i])) {
				f->error = EIO;
				return -1;
			}
		}
		found = free[0];
	} else if (found < 0) {
		f->error = ENOENT;
		return -1;
	}
	f->lba = (uint32_t) found;
	f->length = (uint32_t) dir[port][found].size;
	f->offset = 0;
	return 0;
}

static bool fileSectorStart(int port) {
	struct File* f = transfer[port].file;
	int device = (int) f->deviceId;
	int sector = sectorOf(port, (int) f->lba, f->offset);
	if (sector < 0) return false;
	return buOperation[port] == 3 ? cardWriteSector(device, sector, transfer[port].data) : cardReadSector(device, sector, transfer[port].data);
}

static void fileSectorDone(int port) {
	struct File* f = transfer[port].file;
	f->offset += 128;
	transfer[port].data += 128;
	transfer[port].remaining -= 128;
	if (!transfer[port].remaining) {
		uint32_t fd = f->fd;
		unitEnd(port, 0x0004);
		deliverEvent(fd, 0x0004);
	} else if (!fileSectorStart(port)) unitEnd(port, 0x8000);
}

static int __attribute__((section(".romtext.card"), long_call)) busTransfer(struct File* f, uint8_t* data, int size, bool write) {
	int port = portOf((int) f->deviceId);
	if (buOperation[port]) { f->error = EBUSY; return -1; }
	resetCardEvents();
	if (size < 0 || (size & 127) || (f->offset & 127)) {
		f->error = EINVAL;
		return -1;
	}
	if (f->offset > f->length) { f->error = EINVAL; return -1; }
	if ((uint32_t) size > f->length - f->offset) size = (int) (f->length - f->offset);
	if (f->flags & FILE_ASYNC) {
		undeliverEvent(f->fd, 0x0004);
		if (!size) { deliverEvent(EVENT_SWCARD, 0x0004); return 0; }
		uint32_t sr = interruptsOff();
		buOperation[port] = write ? 3 : 2;
		transfer[port].file = f;
		transfer[port].data = data;
		transfer[port].remaining = size;
		if (!fileSectorStart(port)) {
			unitEnd(port, 0x8000);
			interruptsBack(sr);
			f->error = EBUSY;
			return -1;
		}
		interruptsBack(sr);
		return 0;
	}
	int done = 0;
	for (; done < size && f->offset < f->length; done += 128, f->offset += 128) {
		int sector = sectorOf(port, (int) f->lba, f->offset);
		bool ok = sector >= 0 && (write ? sectorWrite((int) f->deviceId, sector, data + done) : sectorRead((int) f->deviceId, sector, data + done));
		if (!ok) {
			f->error = EIO;
			deliverEvent(EVENT_SWCARD, 0x8000);
			return -1;
		}
	}
	return done;
}

static int busRead(struct File* f, void* data, int size) {
	return busTransfer(f, data, size, false);
}

static int busWrite(struct File* f, void* data, int size) {
	return busTransfer(f, data, size, true);
}

static int busClose(struct File* f) {
	// Do not let a recycled FCB redirect an in-flight save into a different file.
	if (transfer[portOf((int) f->deviceId)].file == f) { f->error = EBUSY; return -1; }
	return 0;
}

static int __attribute__((section(".romtext.card"))) busErase(struct File* f, const char* name) {
	int port = portOf((int) f->deviceId);
	if (buOperation[port] || !checkCard((int) f->deviceId)) return 0;
	int i = findFile(port, name);
	if (i < 0) return 0;
	// Validate the complete chain before modifying it; malformed loops must not
	// hang the BIOS or partially erase a different file.
	uint32_t visited = 0;
	for (int at = i; at != -1; at = dir[port][at].next) {
		if (at < 0 || at >= 15 || (visited & (1u << at))) return 0;
		if (at != i && dir[port][at].state != 0x52 && dir[port][at].state != 0x53) return 0;
		visited |= 1u << at;
	}
	while (i >= 0 && i < 15) {
		struct Frame* e = &dir[port][i];
		int next = e->next;
		e->state = (e->state & 0x0f) | 0xa0;
		if (!saveFrame((int) f->deviceId, i)) return 0;
		i = next;
	}
	return 1;
}

static int busFormat(struct File* f) {
	if (buOperation[portOf((int) f->deviceId)]) return 0;
	return format((int) f->deviceId);
}

static int busRename(struct File* from, const char* oldName, struct File* to, const char* newName) {
	if (from->deviceId != to->deviceId) return 0;
	int port = portOf((int) from->deviceId);
	if (buOperation[port] || !checkCard((int) from->deviceId)) return 0;
	int i = findFile(port, oldName);
	if (i < 0 || findFile(port, newName) >= 0) return 0;
	memset(dir[port][i].name, 0, sizeof dir[port][i].name);
	strncpy(dir[port][i].name, newName, 20);
	return saveFrame((int) from->deviceId, i);
}

static int listPort, listNext;
static char listPattern[24];

static struct DirEntry* busNext(struct File* f, struct DirEntry* out) {
	for (; listNext < 15; listNext++) {
		struct Frame* e = &dir[listPort][listNext];
		if (e->state != 0x51 || !patternMatch(listPattern, e->name)) continue;
		memset(out, 0, sizeof *out);
		strncpy(out->name, e->name, 20);
		out->size = (uint32_t) e->size;
		out->lba = (uint32_t) (listNext + 1) * 64;
		out->attributes = 0x50;
		listNext++;
		return out;
	}
	return NULL;
}

static struct DirEntry* busFirst(struct File* f, const char* pattern, struct DirEntry* out) {
	listPort = portOf((int) f->deviceId);
	if (!checkCard((int) f->deviceId)) return NULL;
	strncpy(listPattern, pattern && *pattern ? pattern : "*", sizeof listPattern - 1);
	listNext = 0;
	return busNext(f, out);
}

static const struct Device busDevice = {
	"bu", DEVICE_BLOCK | DEVICE_FS | 0x04, 128, "MEMORY CARD", NULL, busOpen, NULL, busClose, NULL, busRead, busWrite, busErase, NULL,
	busFirst, busNext, busFormat, NULL, busRename, NULL, NULL,
};

void addCardDevice(void) {
	addDevice(&busDevice);
}

// _bu_init: each card's header read, written to sector 3Fh when the card is flagged new (never written
// since it went in, which the write clears), then its directory and broken-sector list (sectors 1-35)
// read, the ports taking turns at each vertical blank. It returns when that is done, as retail
// consoles do (about 75 frames).
int busInit(void) {
	uint8_t sector[2][128];
	buOperation[0] = buOperation[1] = 0;
	uint32_t sr;
	__asm__ volatile("mfc0 %0, $12" : "=r"(sr));
	if (!(sr & 1)) return 0;
	bool present[2] = { true, true };
	for (int step = -1; step <= 35; step++) {
		bool queued[2] = { false, false };
		for (int port = 0; port < 2; port++) {
			if (!present[port]) continue;
			int device = port << 4;
			if (step < 0) queued[port] = cardReadSector(device, 0, sector[port]);
			else if (step == 0) {
				if (cardStatus(port) != 0x21) continue;
				cardAllowNew();
				queued[port] = cardWriteSector(device, 0x3f, sector[port]);
			} else queued[port] = cardReadSector(device, step, sector[port]);
		}
		for (int port = 0; port < 2; port++) {
			if (queued[port] && cardWait(port) == 0x11) present[port] = false;
		}
	}
	// (it returns two vertical blanks after the last sector, as on a console)
	for (uint32_t at = ticks; ticks - at < 2;) {}
	return 0;
}
