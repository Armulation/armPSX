/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Booting: the kernel set up, the disc's SYSTEM.CNF read (or PSX.EXE taken), the kernel set up as it
 * asks, user RAM cleared, the SPU left as games find it, and the game started. Without a bootable disc it runs
 * the original card/audio browser through the shell entry point (0x80030000). The order of these steps and the SPU's reverb defaults
 * follow PCSX-Redux's OpenBIOS (MIT, Copyright (c) 2019-2026 PCSX-Redux authors). */

#include "kernel.h"

extern char bootPath[128];
extern struct ExeHeader bootHeader;
void intro(void);

#define SPU16(a) REG16(0xbf801c00 + (a))

static void spuMute(void) {
	SPU16(0x186) = 0;
	SPU16(0x184) = 0;
	SPU16(0x182) = 0;
	SPU16(0x180) = 0;
}

// The reverb's work area cleared and its defaults set, as games that don't set them find them.
static void spuHandOff(void) {
	static const uint16_t reverb[32] = {
		0x033d, 0x0231, 0x7e00, 0x5000, 0xb400, 0xb000, 0x4c00, 0xb000, 0x6000, 0x5400, 0x1ed6, 0x1a31, 0x1d14, 0x183b, 0x1bc2, 0x16b2,
		0x1a32, 0x15ef, 0x15ee, 0x1055, 0x1334, 0x0f2d, 0x11f6, 0x0c5d, 0x1056, 0x0ae1, 0x0ae0, 0x07a2, 0x0464, 0x0232, 0x8000, 0x8000,
	};
	const uint32_t base = 0xe128u << 3;
	SPU16(0x1aa) = 0x8000;
	SPU16(0x1ac) = 4;
	SPU16(0x1a6) = 0xe128;
	SPU16(0x1aa) = 0x8020;
	for (int i = 0; i < 100000 && (SPU16(0x1ae) & 0x30) != 0x20; i++) {}
	uint32_t dpcr = DPCR;
	DPCR = dpcr | 0x00080000;
	REG32(0xbf8010c0) = 0x00010000;
	REG32(0xbf8010c4) = ((0x80000 - base) / 64) << 16 | 0x10;
	REG32(0xbf8010c8) = 0x01000201;
	for (int i = 0; i < 1000000 && (REG32(0xbf8010c8) & 0x01000000); i++) {}
	busyloop(0x10000);
	DPCR = dpcr;
	SPU16(0x1aa) = 0x8000;
	for (int i = 0; i < 32; i++) SPU16(0x1c0 + i * 2) = reverb[i];
	SPU16(0x1a2) = 0xe128;
	SPU16(0x198) = 0xffff;
	SPU16(0x19a) = 0x00ff;
	SPU16(0x1b0) = 0;
	SPU16(0x1b2) = 0;
	SPU16(0x184) = 0x5ebc;
	SPU16(0x186) = 0x5ebc;
	SPU16(0x180) = 0x3fff;
	SPU16(0x182) = 0x37ef;
	SPU16(0x1aa) = 0xc085;
}

// SYSTEM.CNF's "KEY = value" lines: a hexadecimal number, or (BOOT) the path and its arguments.
static const char* findKey(const char* cnf, const char* key) {
	size_t n = strlen(key);
	for (const char* line = cnf; line && *line;) {
		while (*line == ' ' || *line == '\t') line++;
		if (!strncmp(line, key, n)) {
			const char* p = line + n;
			while (*p == ' ' || *p == '\t') p++;
			if (*p == '=') {
				p++;
				while (*p == ' ' || *p == '\t') p++;
				return p;
			}
		}
		line = strpbrk(line, "\r\n");
		while (line && (*line == '\r' || *line == '\n')) line++;
	}
	return NULL;
}

static uint32_t hexKey(const char* cnf, const char* key, uint32_t otherwise) {
	const char* p = findKey(cnf, key);
	if (!p || todigit(*p) >= 16) return otherwise;
	return (uint32_t) strtoul(p, NULL, 16);
}

static void bootKey(const char* cnf, char* path, char* args) {
	const char* p = findKey(cnf, "BOOT");
	*args = 0;
	if (!p) return;
	int n = 0;
	while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && n < 127) path[n++] = *p++;
	path[n] = 0;
	if (*p == ' ' || *p == '\t') {
		p++;
		int k = 0;
		while (*p && *p != '\r' && *p != '\n' && k < 127) args[k++] = *p++;
		args[k] = 0;
	}
}

// The intro (intro.c), run from where the shell would be loaded so that an emulator's fast boot skips it.
static void runIntro(void) {
	volatile uint32_t* shell = (uint32_t*) 0x80030000;
	uint32_t at = (uint32_t) intro;
	shell[0] = 0x3c080000 | at >> 16;
	shell[1] = 0x35080000 | (at & 0xffff);
	shell[2] = 0x01000008;
	shell[3] = 0;
	flushCache();
	((void (*)(void)) 0x80030000)();
}

// No game to boot: run the browser through the shell hook (also used for loading EXEs).
static void noDisc(void) {
	volatile uint32_t* shell = (uint32_t*) 0x80030000;
	uint32_t at=(uint32_t)browser;
	shell[0]=0x3c080000|(at>>16);
	shell[1]=0x35080000|(at&0xffff);
	shell[2]=0x01000008;
	shell[3]=0;
	flushCache();
	leaveCritical();
	((void (*)(void)) 0x80030000)();
}

void bootMain(void) {
	__asm__ volatile("mtc0 %0, $12" : : "r"(0x40000000));
	spuMute();
	globals60.ramSize = 2;
	globals60.unk1 = 0;
	globals60.unk2 = 0xff;
	kernelStart();
	kernelSetup(4, 16, 0x801fff00);
	GPU_STATUS = 0x00000000;
	DPCR = 0x07654321;
	DICR = 0;
	runIntro();
	GPU_STATUS = 0x00000000;
	spuMute();
	if (!cdInit() || cdBootMedia()!=1) noDisc();
	// (boot's buffers in user RAM, cleared before the game starts)
	char* cnf = (char*) 0x801f0000;
	char* args = (char*) 0x180;
	uint32_t threads = 4, events = 16, stack = 0x801fff00;
	strcpy(bootPath, "cdrom:PSX.EXE;1");
	int fd = fileOpen("cdrom:SYSTEM.CNF;1", FILE_READ);
	*args = 0;
	if (fd >= 0) {
		int n = fileRead(fd, cnf, 2048);
		fileClose(fd);
		if (n > 0) {
			cnf[n] = 0;
			threads = hexKey(cnf, "TCB", 4);
			events = hexKey(cnf, "EVENT", 16);
			stack = hexKey(cnf, "STACK", 0x801fff00);
			bootKey(cnf, bootPath, args);
		}
	}
	kernelSetup((int) threads, (int) events, stack);
	cdOpenEvents();
	// User RAM cleared, all of it (what a game reads before writing is zero)
	for (uint32_t* p = (uint32_t*) 0xa0010000; (uint32_t) p < 0xa0200000; p++) *p = 0;
	spuHandOff();
	if (!loadExe(bootPath, &bootHeader)) noDisc();
	bootHeader.stackStart = stack;
	bootHeader.stackSize = 0;
	enterCritical();
	GPU_STATUS = 0x03000000;
	__asm__ volatile("ctc2 %0, $24\n\tctc2 %1, $25\n\tctc2 %2, $26\n\tctc2 %3, $29\n\tctc2 %4, $30"
	                 : : "r"(0x01400000), "r"(0x00f00000), "r"(0x400), "r"(0x155), "r"(0x100));
	bootExec(&bootHeader, 1, NULL);
	systemError(0x42, 0);
}
