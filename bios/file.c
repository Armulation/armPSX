/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Files: the kernel's file control blocks and devices ("cdrom:", "bu00:", "tty:"), the B0 table's
 * file calls, and the console. */

#include "kernel.h"

static struct File files[FILES];
static struct Device devices[DEVICES];
int lastError;
static struct JmpBuf ioAbortBuffer;

static struct File* fileOf(int fd) {
	if (fd < 0 || fd >= FILES || !files[fd].flags) return NULL;
	return &files[fd];
}

// A path's device ("bu10:NAME" is "bu" with unit 0x10) and what follows its colon.
static struct Device* parse(const char* path, uint32_t* unit, const char** rest) {
	if (!path) return NULL;
	while (*path == ' ') path++;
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
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return -1; }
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

int fileClose(volatile int fd) {
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return -1; }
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
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return -1; }
	struct File* f = fileOf(fd);
	if (!f) {
		lastError = EBADF;
		return -1;
	}
	if (whence == 0) f->offset = (uint32_t) offset;
	else if (whence == 1) f->offset += (uint32_t) offset;
	else if (whence == 2) {} // Retail SEEK_END leaves the position unchanged.
	else {
		f->error = EINVAL;
		lastError = EINVAL;
		return -1;
	}
	return (int) f->offset;
}

static int fileTransfer(int fd,void* buffer,int size,bool write) {
 struct File* f=fileOf(fd);
 if (!f) { lastError=EBADF; return -1; }
 struct Device* d=f->device;
 if (size<0) { f->error=lastError=EINVAL; return -1; }
 cdevscan();
 f->buffer=buffer; f->count=(uint32_t)size;
 int n;
 if (!(d->flags & DEVICE_FS) && d->action) {
  if (d->flags & DEVICE_BLOCK) {
   if (!d->blockSize || f->offset % d->blockSize) { f->error=lastError=EINVAL; return -1; }
   f->count/=d->blockSize;
  }
  n=d->action(f,write ? 2 : 1);
  if (n>0) f->offset+=(uint32_t)n;
 } else {
  if (write ? !d->write : !d->read) { f->error=lastError=EBADF; return -1; }
  n=write ? d->write(f,buffer,size) : d->read(f,buffer,size);
 }
 if (n<0) lastError=(int)f->error;
 return n;
}
int fileRead(int fd,void* buffer,int size) {
 if (setjmp(&ioAbortBuffer)) { lastError=EIO; return -1; }
 return fileTransfer(fd,buffer,size,false);
}
int fileWrite(int fd,void* buffer,int size) {
 if (setjmp(&ioAbortBuffer)) { lastError=EIO; return -1; }
 return fileTransfer(fd,buffer,size,true);
}

int fileIoctl(int fd, int cmd, int arg) {
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return -1; }
	struct File* f = fileOf(fd);
	if (!f) { lastError=EBADF; return -1; }
	if (!f->device->ioctl) { f->error=lastError=EINVAL; return -1; }
	int r=f->device->ioctl(f,cmd,arg);
	if (r<0) lastError=(int)f->error;
	return r;
}

int fileGetc(int fd) {
	uint8_t c;
	return fileRead(fd, &c, 1) == 1 ? (int)(int8_t)c : -1;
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
	if (!f) { lastError=EBADF; return -1; }
	return (int)f->error;
}

int fileTest(const char* name) {
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return -1; }
 uint32_t unit; const char* rest;
 struct Device* d=parse(name,&unit,&rest);
 if (!d) { lastError=ENODEV; return -1; }
 return d->check ? d->check() : 0;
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
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return 0; }
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	int r=d && d->erase ? d->erase(&scratch, rest) : 0;
	if (!r && d) lastError=scratch.error ? (int)scratch.error : EIO;
	return r;
}

int fileUndelete(const char* path) {
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return 0; }
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	int r=d && d->undelete ? d->undelete(&scratch, rest) : 0;
	if (!r && d) lastError=scratch.error ? (int)scratch.error : EIO;
	return r;
}

int fileFormat(const char* path) {
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return 0; }
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	int r=d && d->format ? d->format(&scratch) : 0;
	if (!r && d) lastError=scratch.error ? (int)scratch.error : EIO;
	return r;
}

int fileChdir(const char* path) {
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return 0; }
	const char* rest;
	struct Device* d = deviceCall(path, &rest);
	int r=d && d->chdir ? d->chdir(&scratch, rest) : 0;
	if (!r && d) lastError=scratch.error ? (int)scratch.error : EIO;
	return r;
}

int fileRename(const char* from, const char* to) {
	if (setjmp(&ioAbortBuffer)) { lastError=EIO; return 0; }
	const char *restFrom, *restTo;
	struct Device* d = deviceCall(from, &restFrom);
	uint32_t unit;
	struct Device* e = parse(to, &unit, &restTo);
	if (!d || !e) { lastError=ENODEV; return 0; }
	if (d != e || scratch.deviceId != unit) { lastError=18; return 0; }
	if (!d->rename) { lastError=EIO; return 0; }
	static struct File other;
	other = scratch;
	other.deviceId = unit;
	int r=d->rename(&scratch, restFrom, &other, restTo);
	if (!r) lastError=scratch.error ? (int)scratch.error : EIO;
	return r;
}

static struct File listing;

struct DirEntry* fileFirst(const char* pattern, struct DirEntry* out) {
	const char* rest;
	memset(&listing, 0, sizeof listing);
	struct Device* d = parse(pattern, &listing.deviceId, &rest);
	listing.device = d;
	if (!d || !d->firstFile) {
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

int ttyOpen(struct File* f, const char* name, int mode) {
	if (f->deviceId>1) { f->error=6; return -1; }
	return 0;
}

int ttyAction(struct File* f,int action) { return 0; }
int ttyIoctl(struct File* f,int cmd,int arg) { f->error=EINVAL; return -1; }

static int ttyRead(struct File* f, void* buffer, int size) {
	return 0;
}

// (nothing is written, as retail consoles without a debug terminal report)
static int ttyWrite(struct File* f, void* buffer, int size) {
	return 0;
}

static const struct Device ttyDevice = {
 .name="tty", .flags=DEVICE_CHAR, .blockSize=1, .desc="CONSOLE",
 .open=ttyOpen, .read=ttyRead, .write=ttyWrite,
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
 if (!s) return NULL;
 char* p=s;
 for (;;) {
  int c=ttyGetchar();
  if (c<0) { *p=0; return s; }
  if (c=='\b' || c==127) {
   if (p>s) { p--; ttyPutchar('\b'); ttyPutchar(' '); ttyPutchar('\b'); }
   continue;
  }
  if (c=='\t') c=' ';
  if (c=='\r' || c=='\n') { ttyPutchar('\n'); *p=0; return s; }
  bool quoted=c==0x16;
  if (quoted) c=ttyGetchar();
  if ((quoted || (c>=32 && c!=127)) && c>=0 && p<s+125) { *p++=(char)c; ttyPutchar(c); }
  else ttyPutchar(7);
 }
}

void ttyPuts(const char* s) {
	while (s && *s) ttyPutchar(*s++);
}

int cdevscan(void) {
	for (int i=0;i<FILES;i++) if ((files[i].flags & 0x1000) && files[i].device->ioctl) files[i].device->ioctl(&files[i],0x6602,0);
	return 0;
}

void ioAbortRaw(int code) {
	if (ioAbortBuffer.ra) longjmp(&ioAbortBuffer,code ? code : 1);
	systemError(0x42,code);
}

void ioAbort(const char* a, const char* b) {
	printf("ioabort: %s %s\n", a ? a : "", b ? b : "");
	ioAbortRaw(1);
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
