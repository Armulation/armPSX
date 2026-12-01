/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Patches games make to the kernel: libraries call GetB0Table/GetC0Table, then rewrite kernel code at
 * offsets of the retail kernel. The code around the call is recognised by its hash (masked where it
 * differs between games) and what the patch was for is done instead, the game's own patch code
 * stepped over. The hashes, masks and what each patch needs come from PCSX-Redux's OpenBIOS:
 *
 * MIT License
 * Copyright (c) 2021 PCSX-Redux authors
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
 * associated documentation files (the "Software"), to deal in the Software without restriction,
 * including without limitation the rights to use, copy, modify, merge, publish, distribute,
 * sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions: The above copyright notice and this
 * permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
 * NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES
 * OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#include "kernel.h"

void padResume(void);
void padPause(void);
void padOutputSet(uint8_t* a, int aSize, uint8_t* b, int bSize);
void patchRemoveClearPad(void);
void patchSendPad(void);
void patchKeepSlotOnAbort(void);

enum { PASS, STEPPED, OTHER };

static uint32_t hashOne(uint32_t a) {
	a = (a ^ 61) ^ (a >> 16);
	a += a << 3;
	a ^= a >> 4;
	a *= 0x27d4eb2f;
	a ^= a >> 15;
	return a;
}

// The words' hash, each word kept whole (mask 0), its upper half (1), its opcode (2) or none (3).
static uint32_t patchHash(const uint32_t* p, uint32_t maskWord, unsigned n) {
	const uint8_t* masks = (const uint8_t*) &maskWord;
	uint32_t hash = 0x5810d659, mask = 1;
	while (n--) {
		uint32_t w = *p++;
		if (mask == 1) mask = *masks++ | 0x100u;
		switch (mask & 3) {
		case 1: w &= 0xffff0000; break;
		case 2: w &= 0xfc000000; break;
		case 3: w = 0; break;
		}
		mask >>= 2;
		hash += hashOne(w);
		hash *= 0xb503198f;
	}
	return hash;
}

static void storeAt(uint32_t hi, uint32_t lo, uint32_t value) {
	uint32_t a = ((hi & 0xffff) << 16) + (uint32_t) (int32_t) (int16_t) (lo & 0xffff);
	*(uint32_t*) a = value;
}

// Each returns STEPPED after branching the game past its patch (ra[2], ra[3]), or PASS to let it run.
static int padPatch1(uint32_t* ra) {
	patchKeepSlotOnAbort();
	storeAt(ra[3], ra[4], (uint32_t) padResume);
	storeAt(ra[6], ra[7], (uint32_t) padPause);
	ra[2] = 11 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

static int padPatch2(uint32_t* ra) {
	patchKeepSlotOnAbort();
	storeAt(ra[1], ra[3], (uint32_t) padResume);
	storeAt(ra[4], ra[7], (uint32_t) padPause);
	ra[2] = 10 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

static int padPatch3(uint32_t* ra) {
	patchKeepSlotOnAbort();
	ra[2] = 2 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

static int clearPadPatch1(uint32_t* ra) {
	patchRemoveClearPad();
	ra[2] = 7 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

static int clearPadPatch2(uint32_t* ra) {
	patchRemoveClearPad();
	ra[2] = 5 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

static int sendPadPatch1(uint32_t* ra) {
	patchSendPad();
	storeAt(ra[7], ra[8], (uint32_t) padOutputSet);
	ra[2] = 15 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

static int sendPadPatch2(uint32_t* ra) {
	patchSendPad();
	storeAt(ra[3], ra[7], (uint32_t) padOutputSet);
	ra[2] = 12 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

// (the card driver here has no IRQ handler nor fifo write for these to change)
static int cardInfoPatch(uint32_t* ra) {
	ra[2] = 0 | 0x10000000;
	ra[3] = 0;
	ra[5] = 0;
	return STEPPED;
}

static int cardDelayPatch(uint32_t* ra) {
	// Skip the complete copy loop, including its final store in the loop's
	// branch delay slot (word 12). Resuming there writes through the still
	// unmodified B0 table pointer and corrupts kernel code at B0+0x9c4.
	ra[2] = 10 | 0x10000000;
	ra[3] = 0;
	return STEPPED;
}

static int passPatch(uint32_t* ra) {
	return PASS;
}

struct Patch {
	uint32_t hash;
	int (*run)(uint32_t* ra);
};

static const struct Patch patchesB0[] = {
	{ 0x5123f82a, cardInfoPatch }, { 0x0bc81000, cardDelayPatch }, { 0xc29df18f, cardDelayPatch }, { 0xf803a6a6, padPatch1 },
	{ 0x6dee1051, padPatch2 },     { 0x012afc0a, padPatch3 },      { 0xcef165ba, clearPadPatch1 }, { 0x5df8cc5d, clearPadPatch2 },
	{ 0xa1c49b0e, sendPadPatch1 }, { 0x561b6ad1, sendPadPatch2 },
};

// (the exception handler keeps the retail one's layout, so these games' handler patches land where
// they mean to)
static const struct Patch patchesC0[] = {
	{ 0x95c14c17, passPatch }, { 0xf80aeee3, passPatch }, { 0x5753f599, passPatch }, { 0x847eabf2, passPatch },
	{ 0x2a81bbef, passPatch }, { 0x61c914a1, passPatch }, { 0xc223044d, passPatch }, { 0xbf873c49, passPatch },
};

// A table lookup is not proof that the caller patches the kernel. Report it
// neutrally and leave the caller intact. Bound both RAM usage and log traffic.
static struct { uint32_t hash; int table; } unrecognized[16];
static unsigned unrecognizedCount;
static void reportTableAccess(const uint32_t* ra,int table,uint32_t hash) {
 for (unsigned i=0;i<unrecognizedCount && i<16;i++)
  if (unrecognized[i].table==table && unrecognized[i].hash==hash) return;
 if (unrecognizedCount<16) {
  unrecognized[unrecognizedCount].hash=hash;
  unrecognized[unrecognizedCount++].table=table;
  printf("[OpenBIOS] unrecognized %s table access pc=%08x hash=%08x\n",table ? "C0" : "B0",(uint32_t)ra,hash);
 } else if (unrecognizedCount==16) {
  unrecognizedCount++;
  printf("[OpenBIOS] further unrecognized table access reports suppressed\n");
 }
}

void patchHook(uint32_t* ra, int table) {
	if (!ra[0] && !ra[1] && !ra[3]) return;
	uint32_t hash = patchHash(ra, table ? 0x5aa45555 : 0xffc9a655, 16);
	const struct Patch* list = table ? patchesC0 : patchesB0;
	int count = table ? (int) (sizeof patchesC0 / sizeof *patchesC0) : (int) (sizeof patchesB0 / sizeof *patchesB0);
	for (int i = 0; i < count; i++) {
		if (list[i].hash != hash) continue;
		if (list[i].run(ra) == PASS) return;
		ra[0] = 0;
		ra[1] = 0;
		flushCache();
		return;
	}
	reportTableAccess(ra,table,hash);
	// An unrecognized caller is left to run, including ordinary table lookups.
}
