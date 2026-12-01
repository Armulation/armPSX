/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * PS-X EXE files: their header, their code loaded, and LoadExec (another executable started, or the
 * boot one again when it can't be). */

#include "kernel.h"

char bootPath[128];
struct ExeHeader bootHeader;

// The header's fields from 0x10 (the rest of the structure isn't touched); the code starts at 0x800.
static bool readHeader(int fd, struct ExeHeader* h) {
	static uint8_t head[2048];
	if (fileRead(fd, head, 2048) < 2048 || memcmp(head, "PS-X EXE", 8)) return false;
	memcpy(h, head + 16, 60);
	return fileSeek(fd, 2048, 0) == 2048;
}

int loadExeHeader(const char* path, struct ExeHeader* h) {
	int fd = fileOpen(path, FILE_READ);
	if (fd < 0) return 0;
	bool ok = readHeader(fd, h);
	fileClose(fd);
	return ok;
}

int loadExe(const char* path, struct ExeHeader* h) {
	int fd = fileOpen(path, FILE_READ);
	if (fd < 0) return 0;
	bool ok = readHeader(fd, h) && fileRead(fd, (void*) h->textAddr, (int) h->textSize) == (int) h->textSize;
	fileClose(fd);
	flushCache();
	return ok;
}

void loadAndExec(const char* path, uint32_t stack, uint32_t stackSize) {
	// The name in capitals after its device, with ";1" when it has no version
	char name[64];
	int n = 0;
	while (*path && *path != ':' && n < 60) name[n++] = *path++;
	while (*path && n < 60) name[n++] = (char) toupper(*path++);
	name[n] = 0;
	if (!strchr(name, ';') && n < 60) strcat(name, ";1");
	static struct ExeHeader h;
	uint32_t keptStack = bootHeader.stackStart, keptSize = bootHeader.stackSize;
	leaveCritical();
	if (loadExe(name, &h)) {
		h.stackStart = stack;
		h.stackSize = stackSize;
		exec(&h, 1, NULL);
	}
	leaveCritical();
	if (loadExe(bootPath, &bootHeader)) {
		bootHeader.stackStart = keptStack;
		bootHeader.stackSize = keptSize;
		exec(&bootHeader, 1, NULL);
	}
	systemError(0x41, 0);
}
