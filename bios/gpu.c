/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The A0 table's GPU calls: rectangles written to VRAM, commands and lists sent, waiting for the GPU. */

#include "kernel.h"

#define DMA2_MADR REG32(0xbf8010a0)
#define DMA2_BCR REG32(0xbf8010a4)
#define DMA2_CHCR REG32(0xbf8010a8)

uint32_t gpuAbort(void) {
	DMA2_CHCR = 0x401;
	GPU_STATUS = 0x04000000;
	GPU_STATUS = 0x02000000;
	GPU_STATUS = 0x01000000;
	return 0x1f801814;
}

int gpuSync(void) {
	int wait = 0x10000000;
	if (!(GPU_STATUS & 0x60000000)) {
		while (!(GPU_STATUS & 0x10000000)) {
			if (!wait--) {
				gpuAbort();
				return -1;
			}
		}
		return 0;
	}
	while (DMA2_CHCR & 0x1000000) {
		if (!wait--) {
			gpuAbort();
			return -1;
		}
	}
	while (!(GPU_STATUS & 0x10000000)) {}
	GPU_STATUS = 0x4000000;
	return 0;
}

uintptr_t gpuDw(unsigned x, unsigned y, unsigned w, unsigned h, const uint32_t* src) {
	for (int wait = 0x100000; !(GPU_STATUS & 0x04000000) && wait; wait--) {}
	GPU_DATA = 0xa0000000;
	GPU_DATA = y << 16 | (x & 0xffff);
	GPU_DATA = h << 16 | (w & 0xffff);
	for (unsigned n = w * h / 2; n; n--) GPU_DATA = *src++;
	return (uintptr_t)src;
}

uint32_t gpuMemToVram(unsigned x, unsigned y, unsigned w, unsigned h, const void* src) {
	gpuSync();
	GPU_DATA = 0xa0000000;
	GPU_DATA = y << 16 | (x & 0xffff);
	GPU_DATA = h << 16 | (w & 0xffff);
	GPU_STATUS = 0x4000002;
	DPCR |= 0x800;
	DMA2_MADR = (uint32_t) src;
	DMA2_BCR = ((w * h / 2) >> 4) << 16 | 0x10;
	DMA2_CHCR = 0x1000201;
	return 0x1f801810;
}

void gpuSendGp1(uint32_t command) {
	GPU_STATUS = command;
}

int gpuCommand(uint32_t command) {
	int r = gpuSync();
	GPU_DATA = command;
	return r;
}

int gpuCommands(const uint32_t* commands, int count) {
	gpuSync();
	while (count-- > 0) GPU_DATA = *commands++;
	return 0;
}

void gpuSendPackets(const uint32_t* list) {
	gpuSync();
	GPU_STATUS = 0x04000002;
	DICR = 0;
	DPCR |= 0x800;
	DMA2_MADR = (uint32_t) list;
	DMA2_BCR = 0;
	DMA2_CHCR = 0x01000401;
}

uint32_t gpuStatus(void) {
	return GPU_STATUS;
}
