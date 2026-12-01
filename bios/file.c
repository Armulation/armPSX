/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Files: the kernel's file control blocks and devices ("cdrom:", "bu00:", "tty:"), the B0 table's
 * file calls, and the console. */

#include "kernel.h"

static struct File files[FILES];
static struct Device devices[DEVICES];
int lastError;

static struct File* fileOf(int fd) {
	if (fd < 0 || fd >= FILES || !files[fd].flags) return NULL;
	return &files[fd];
}

// A path's device ("bu10:NAME" is "bu" with unit 0x10) and what follows its colon.
static struct Device* parse(const char* path, uint32_t* unit, const char** rest) {
	char name[16];
	int n = 0;
	while (path[n] && path[n] != ':' && n < 15) n++;
	if (path[n] != ':') return NULL;
	int letters = 0;
	while (letters < n && !(path[letters] >= '0' && path[letters] <= '9')) letters++;
	memcpy(name, path, (size_t) letters);
	name[letters] = 0;
	*unit = 0;
	for (int i = letters; i < n; i++) *unit = *unit * 16 + (uint32_t) todigit(path[i]);
	*rest = path + n + 1;
	for (int i = 0; i < DEVICES; i++) {
		if (devices[i].name && !strcmp(devices[i].name, name)) return &devices[i];
	}
	return NULL;
}

static int freeFile(void) {
	for (int i = 0; i < FILES; i++) {
		if (!files[i].flags) return i;
	}
	return -1;
}

int fileOpen(const char* path, int mode) {
	int fd = freeFile();
	if (fd < 0) {
		lastError = EMFILE;
		return -1;
	}
	struct File* f = &files[fd];
	const char* rest;
	struct Device* d = parse(path, &f->deviceId, &rest);
	if (!d || !d->open) {
		lastError = ENODEV;
		return -1;
	}
	memset(f, 0, sizeof *f);
	parse(path, &f->deviceId, &rest);
	f->flags = (uint32_t) mode ? (uint32_t) mode : FILE_READ;
	f->device = d;
	f->fd = (uint32_t) fd;
	f->deviceFlags = d->flags;
	if (d->open(f, rest, mode) < 0) {
		lastError = (int) f->error;
		f->flags = 0;
		return -1;
	}
	return fd;
}

int fileClose(int fd) {
	struct File* f = fileOf(fd);
	if (!f) {
		lastError = EBADF;
		return -1;
	}
	if (f->device->close && f->device->close(f) < 0) {
		lastError = (int) f->error;
		return -1;
	}
	f->flags = 0;
	return fd;
}

int fileSeek(int fd, int offset, int whence) {
	struct File* f = fileOf(fd);
	if (!f) {
		lastError = EBADF;
		return -1;
	}
	if (whence == 0) f->offset = (uint32_t) offset;
	else if (whence == 1) f->offset += (uint32_t) offset;
	else {
		f->error = EINVAL;
		lastError = EINVAL;
		return -1;
	}
	return (int) f->offset;
}

int fileRead(int fd, void* buffer, int size) {
	struct File* f = fileOf(fd);
	// (the mode it was opened with isn't checked: games write files opened for reading)
	if (!f || !f->device->read) {
		lastError = EBADF;
		return -1;
	}
	f->buffer = buffer;
	f->count = (uint32_t) size;
	int n = f->device->read(f, buffer, size);
	if (n < 0) lastError = (int) f->error;
	return n;
}

int fileWrite(int fd, void* buffer, int size) {
	struct File* f = fileOf(fd);
	if (!f || !f->device->write) {
		lastError = EBADF;
		return -1;
	}
	f->buffer = buffer;
	f->count = (uint32_t) size;
	int n = f->device->write(f, buffer, size);
	if (n < 0) lastError = (int) f->error;
	return n;
}

int fileIoctl(int fd, int cmd, int arg) {
	struct File* f = fileOf(fd);
	if (!f) return -1;
	return f->device->ioctl ? f->device->ioctl(f, cmd, arg) : 0;
}

int fileGetc(int fd) {
	uint8_t c;
	return fileRead(fd, &c, 1) == 1 ? c : -1;
}

int filePutc(int c, int fd) {
	uint8_t b = (uint8_t) c;
	return fileWrite(fd, &b, 1);
}

int fileIsTty(int fd) {
	struct File* f = fileOf(fd);
	return f && (f->deviceFlags & DEVICE_CONSOLE);
}

void fileExit(int code) {
	systemError(0x80, code);
}

int fileLastError(void) {
	return lastError;
}

int fileLastErrorOf(int fd) {
	struct File* f = fileOf(fd);
	return f ? (int) f->error : EBADF;
}

int fileTest(const char* name) {
	return 0;
}

// A "dev:" call that isn't about an open file, on a file control block of its own.
static struct File scratch;

static struct Device* deviceCall(const char* path, const char** rest) {
	memset(&scratch, 0, sizeof scratch);
	struct Device* d = parse(path, &scratch.deviceId, rest);
	scratch.device = d;
	if (!d) lastError = ENODEV;
	return d;
}

int fileErase(const char* path) {
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	return d && d->erase ? d->erase(&scratch, rest) : 0;
}

int fileUndelete(const char* path) {
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	return d && d->undelete ? d->undelete(&scratch, rest) : 0;
}

int fileFormat(const char* path) {
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	return d && d->format ? d->format(&scratch) : 0;
}

int fileChdir(const char* path) {
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	return d && d->chdir ? d->chdir(&scratch, rest) : 0;
}

int fileRename(const char* from, const char* to) {
	const char *restFrom, *restTo;
	struct Device* d = deviceCall(from, &restFrom);
	uint32_t unit;
	struct Device* e = parse(to, &unit, &restTo);
	if (!d || d != e || !d->rename) return 0;
	static struct File other;
	other = scratch;
	other.deviceId = unit;
	return d->rename(&scratch, restFrom, &other, restTo);
}

static struct File listing;

struct DirEntry* fileFirst(const char* pattern, struct DirEntry* out) {
	const char* rest;
	memset(&listing, 0, sizeof listing);
	struct Device* d = parse(pattern, &listing.deviceId, &rest);
	listing.device = d;
	if (!d || !d->firstFile) {
		lastError = ENODEV;
		return NULL;
	}
	return d->firstFile(&listing, rest, out);
}

struct DirEntry* fileNext(struct DirEntry* out) {
	return listing.device && listing.device->nextFile ? listing.device->nextFile(&listing, out) : NULL;
}

// '?' any one character, '*' the rest; case ignored.
bool patternMatch(const char* pattern, const char* name) {
	for (; *pattern; pattern++, name++) {
		if (*pattern == '*') return true;
		if (!*name) return false;
		if (*pattern != '?' && toupper(*pattern) != toupper(*name)) return false;
	}
	return !*name;
}

int addDevice(const struct Device* d) {
	for (int i = 0; i < DEVICES; i++) {
		if (devices[i].name && !strcmp(devices[i].name, d->name)) return 0;
	}
	for (int i = 0; i < DEVICES; i++) {
		if (devices[i].name) continue;
		devices[i] = *d;
		if (devices[i].init) devices[i].init();
		return 1;
	}
	return 0;
}

int removeDevice(const char* name) {
	for (int i = 0; i < DEVICES; i++) {
		if (!devices[i].name || strcmp(devices[i].name, name)) continue;
		if (devices[i].deinit) devices[i].deinit();
		devices[i].name = NULL;
		return 1;
	}
	return 0;
}

void printDevices(void) {
	for (int i = 0; i < DEVICES; i++) {
		if (devices[i].name) printf("\t%s:\t%s\n", devices[i].name, devices[i].desc ? devices[i].desc : "");
	}
}

// ---- The console: output goes nowhere (an emulator's TTY sees B0 3Dh), input is empty

static int ttyOpen(struct File* f, const char* name, int mode) {
	return 0;
}

static int ttyRead(struct File* f, void* buffer, int size) {
	return 0;
}

// (nothing is written, as retail consoles without a debug terminal report)
static int ttyWrite(struct File* f, void* buffer, int size) {
	return 0;
}

static const struct Device ttyDevice = {
	"tty", DEVICE_CHAR | DEVICE_CONSOLE, 1, "CONSOLE", NULL, ttyOpen, NULL, NULL, NULL, ttyRead, ttyWrite,
};

void addDummyTty(void) {
	addDevice(&ttyDevice);
}

void reopenStdio(void) {
	fileClose(0);
	fileClose(1);
	fileOpen("tty00:", FILE_READ);
	fileOpen("tty00:", FILE_WRITE);
}

void installStdio(int full) {
	addDummyTty();
	reopenStdio();
}

int ttyGetchar(void) {
	return fileGetc(0);
}

void ttyPutchar(int c) {
	filePutc(c, 1);
}

char* ttyGets(char* s) {
	if (s) *s = 0;
	return s;
}

void ttyPuts(const char* s) {
	while (s && *s) ttyPutchar(*s++);
}

int cdevscan(void) {
	return 0;
}

void ioAbort(const char* a, const char* b) {
	printf("ioabort: %s %s\n", a ? a : "", b ? b : "");
}

void setupFiles(void) {
	memset(files, 0, sizeof files);
	memset(devices, 0, sizeof devices);
	globals.files = files;
	globals.filesSize = sizeof files;
	globals.devices = devices;
	globals.devicesEnd = devices + DEVICES;
	installStdio(0);
	addCdDevice();
	addCardDevice();
}
