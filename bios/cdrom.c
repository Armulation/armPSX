/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The CD-ROM: commands sent and their responses polled (interrupts off), sectors read through the data
 * FIFO, and the disc's ISO 9660 file system as the device "cdrom:". */

#include "kernel.h"

enum {
	INT_DATA = 1,
	INT_COMPLETE = 2,
	INT_ACK = 3,
	INT_ERROR = 5,
};

static uint8_t response[16];
static int responseLength;
static uint8_t cdStatus;
static int cdError;

static void cdIndex(int i) {
	CD_REG(0) = (uint8_t) i;
}

static void cdAck(void) {
	cdIndex(1);
	CD_REG(3) = 0x1f;
	CD_REG(3) = 0x40;
}

// The next interrupt's kind (0 when none comes in time), its response kept.
static int cdWait(void) {
	cdIndex(1);
	int kind = 0;
	for (int i = 0; i < 4000000 && !(kind = CD_REG(3) & 7); i++) {}
	responseLength = 0;
	while ((CD_REG(0) & 0x20) && responseLength < 16) response[responseLength++] = CD_REG(1);
	if (responseLength) cdStatus = response[0];
	cdIndex(1);
	CD_REG(3) = 7;
	I_STAT = ~(uint32_t) IRQ_CDROM;
	return kind;
}

static int cdCommand(uint8_t command, const uint8_t* params, int n) {
	while (CD_REG(0) & 0x80) {}
	cdAck();
	cdIndex(0);
	for (int i = 0; i < n; i++) CD_REG(2) = params[i];
	CD_REG(1) = command;
	// A streaming sector may arrive while the controller is processing a new
	// command (notably Pause after a read). Consume INT1 until its command ACK,
	// rather than leaving that ACK pending and waiting forever for BUSY to clear.
	int kind;
	do { kind = cdWait(); } while (kind == INT_DATA);
	return kind;
}

// A command with a second response (Init, Pause, SeekL, ReadTOC): true when it completes.
static bool cdLong(uint8_t command, const uint8_t* params, int n) {
	if (cdCommand(command, params, n) != INT_ACK) return false;
	return cdWait() == INT_COMPLETE;
}

static uint8_t bcd(int v) {
	return (uint8_t) ((v / 10) << 4 | (v % 10));
}

static bool cdSetLocation(uint32_t lba) {
	lba += 150;
	uint8_t msf[3] = { bcd((int) (lba / 4500)), bcd((int) (lba / 75 % 60)), bcd((int) (lba % 75)) };
	return cdCommand(0x02, msf, 3) == INT_ACK;
}

static void cdStop(void) {
	cdLong(0x09, NULL, 0);
}

// Sectors read (2048 bytes each), the CD's interrupts kept to this; false on an error.
int cdReadSectors(uint32_t lba, int count, void* buffer) {
	uint8_t* to = buffer;
	uint32_t sr = interruptsOff();
	bool ok = false;
	for (int attempt = 0; attempt < 3 && !ok; attempt++) {
		uint8_t mode = 0x80;
		if (cdCommand(0x0e, &mode, 1) != INT_ACK || !cdSetLocation(lba)) continue;
		if (cdCommand(0x06, NULL, 0) != INT_ACK) continue;
		int done = 0;
		while (done < count) {
			if (cdWait() != INT_DATA) break;
			cdIndex(0);
			CD_REG(3) = 0x80;
			for (int i = 0; i < 2048; i++) to[done * 2048 + i] = CD_REG(2);
			done++;
		}
		cdStop();
		ok = done == count;
	}
	cdError = ok ? 0 : 1;
	interruptsBack(sr);
	return ok;
}

int cdInit(void) {
	uint32_t sr = interruptsOff();
	cdIndex(1);
	CD_REG(3) = 0x1f;
	CD_REG(2) = 0x1f;
	cdIndex(0);
	CD_REG(3) = 0;
	bool ok = cdLong(0x0a, NULL, 0);
	interruptsBack(sr);
	// Starting the CD leaves 3 at address 0, which games that follow a null pointer read.
	*(volatile uint32_t*) 0 = 3;
	cdOpenEvents();
	addCdDevice();
	return ok;
}

// The CD's five events (HwCdRom: data, done, acknowledge, end, error), taken when the CD starts. Removing
// the CD closes these handles each time, also once games have been given them again.
static uint32_t cdEvents[5];

void cdOpenEvents(void) {
	static const uint32_t specs[5] = { 0x10, 0x20, 0x40, 0x80, 0x8000 };
	for (int i = 0; i < 5; i++) {
		cdEvents[i] = openEvent(0xf0000003, specs[i], EVENT_MODE_NO_CALLBACK, NULL);
		enableEvent(cdEvents[i]);
	}
}

int cdRemove(void) {
	for (int i = 0; i < 5; i++) closeEvent(cdEvents[i]);
	return 1;
}

void cdInstall(void) {}

int cdEnqueue(int priority) {
	return 0;
}

int cdDequeue(void) {
	return 0;
}

int cdLastError(void) {
	return cdError;
}

uint8_t cdGetStatus(uint8_t* to) {
	cdCommand(0x01, NULL, 0);
	if (to) *to = cdStatus;
	return 1;
}

// The BIOS's own CD calls (CdAsyncSeekL, CdAsyncReadSector...), done at once.
static uint32_t asyncLba;
static uint8_t asyncMode = 0x80;

int cdSeekL(const uint8_t* msf) {
	int m = (msf[0] >> 4) * 10 + (msf[0] & 15), s = (msf[1] >> 4) * 10 + (msf[1] & 15), f = (msf[2] >> 4) * 10 + (msf[2] & 15);
	asyncLba = (uint32_t) ((m * 60 + s) * 75 + f - 150);
	return 1;
}

int cdSetMode(uint8_t mode) {
	asyncMode = mode;
	return 1;
}

int cdRead(int count, void* to, int mode) {
	int ok = cdReadSectors(asyncLba, count, to);
	asyncLba += (uint32_t) count;
	return ok;
}

int cdReadSectorsBlocking(int count, uint32_t lba, void* to) {
	return cdReadSectors(lba, count, to) ? count : -1;
}

// ---- ISO 9660

static uint8_t sector[2048];
static uint32_t rootLba, rootSize, dirLba, dirSize;
static bool volumeRead;

static uint32_t le32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

static bool readVolume(void) {
	if (volumeRead) return true;
	if (!cdReadSectors(16, 1, sector) || memcmp(sector + 1, "CD001", 5)) return false;
	rootLba = dirLba = le32(sector + 156 + 2);
	rootSize = dirSize = le32(sector + 156 + 10);
	volumeRead = true;
	return true;
}

// A record's name against a wanted one: case ignored, its ";1" only compared when asked for.
static bool nameMatch(const uint8_t* name, int length, const char* want, int wantLength) {
	bool version = false;
	for (int i = 0; i < wantLength; i++) version |= want[i] == ';';
	if (!version) {
		for (int i = 0; i < length; i++) {
			if (name[i] == ';') length = i;
		}
	}
	if (length != wantLength) return false;
	for (int i = 0; i < length; i++) {
		if (toupper(name[i]) != toupper(want[i])) return false;
	}
	return true;
}

// An entry of directory (lba, size) by name: its extent and size, flags 2 for a directory.
static bool findEntry(uint32_t lba, uint32_t size, const char* name, int length, uint32_t* outLba, uint32_t* outSize, int* flags) {
	for (uint32_t s = 0; s < (size + 2047) / 2048; s++) {
		if (!cdReadSectors(lba + s, 1, sector)) return false;
		for (int at = 0; at < 2048;) {
			int len = sector[at];
			if (!len) break;
			const uint8_t* r = sector + at;
			int nameLength = r[32];
			if (nameLength && !(nameLength == 1 && r[33] <= 1) && nameMatch(r + 33, nameLength, name, length)) {
				*outLba = le32(r + 2);
				*outSize = le32(r + 10);
				*flags = r[25];
				return true;
			}
			at += len;
		}
	}
	return false;
}

// A path ("\DIR\FILE.EXE;1"): its extent and size.
static bool lookup(const char* path, uint32_t* lba, uint32_t* size, bool* directory) {
	if (!readVolume()) return false;
	uint32_t l = dirLba, s = dirSize;
	if (*path == '\\' || *path == '/') {
		l = rootLba;
		s = rootSize;
	}
	int flags = 2;
	while (*path) {
		while (*path == '\\' || *path == '/') path++;
		if (!*path) break;
		int n = 0;
		while (path[n] && path[n] != '\\' && path[n] != '/') n++;
		if (!findEntry(l, s, path, n, &l, &s, &flags)) return false;
		path += n;
	}
	*lba = l;
	*size = s;
	*directory = flags & 2;
	return true;
}

int cdDevOpen(struct File* f, const char* path, int mode) {
	uint32_t lba, size;
	bool directory;
	if (!lookup(path, &lba, &size, &directory) || directory) {
		f->error = ENOENT;
		return -1;
	}
	f->lba = lba;
	f->length = size;
	f->offset = 0;
	return 0;
}

int cdDevRead(struct File* f, void* buffer, int size) {
	uint8_t* to = buffer;
	if (size < 0) return -1;
	if (f->offset >= f->length) return 0;
	if ((uint32_t) size > f->length - f->offset) size = (int) (f->length - f->offset);
	int done = 0;
	while (done < size) {
		uint32_t lba = f->lba + f->offset / 2048, within = f->offset % 2048;
		int whole = (size - done) / 2048;
		if (!within && whole) {
			if (!cdReadSectors(lba, whole, to + done)) {
				f->error = EIO;
				return -1;
			}
			done += whole * 2048;
			f->offset += (uint32_t) whole * 2048;
			continue;
		}
		if (!cdReadSectors(lba, 1, sector)) {
			f->error = EIO;
			return -1;
		}
		int n = 2048 - (int) within;
		if (n > size - done) n = size - done;
		memcpy(to + done, sector + within, (size_t) n);
		done += n;
		f->offset += (uint32_t) n;
	}
	return done;
}

static int cdDevClose(struct File* f) {
	return 0;
}

int cdDevChdir(struct File* f, const char* path) {
	uint32_t lba, size;
	bool directory;
	if (!lookup(path, &lba, &size, &directory) || !directory) return 0;
	dirLba = lba;
	dirSize = size;
	return 1;
}

static uint32_t listLba, listSize, listSector;
static int listAt;
static char listPattern[24];

struct DirEntry* cdDevNext(struct File* f, struct DirEntry* out) {
	while (listSector < (listSize + 2047) / 2048) {
		if (listAt == 0 && !cdReadSectors(listLba + listSector, 1, sector)) return NULL;
		while (listAt < 2048 && sector[listAt]) {
			const uint8_t* r = sector + listAt;
			listAt += r[0];
			int n = r[32];
			if (!n || (n == 1 && r[33] <= 1)) continue;
			char name[24];
			int k = 0;
			for (; k < n && k < 23; k++) name[k] = (char) r[33 + k];
			name[k] = 0;
			if (!patternMatch(listPattern, name)) continue;
			memset(out, 0, sizeof *out);
			strncpy(out->name, name, 19);
			out->size = le32(r + 10);
			out->lba = le32(r + 2);
			out->attributes = r[25];
			return out;
		}
		listSector++;
		listAt = 0;
	}
	return NULL;
}

struct DirEntry* cdDevFirst(struct File* f, const char* pattern, struct DirEntry* out) {
	// The pattern's directory part, then its name part
	const char* name = pattern;
	for (const char* p = pattern; *p; p++) {
		if (*p == '\\' || *p == '/') name = p + 1;
	}
	char path[64];
	int n = (int) (name - pattern);
	if (n > 63) n = 63;
	memcpy(path, pattern, (size_t) n);
	path[n] = 0;
	bool directory;
	if (n ? !lookup(path, &listLba, &listSize, &directory) : !readVolume()) return NULL;
	if (!n) listLba = dirLba, listSize = dirSize;
	strncpy(listPattern, *name ? name : "*", sizeof listPattern - 1);
	listSector = 0;
	listAt = 0;
	return cdDevNext(f, out);
}

static const struct Device cdDevice = {
	"cdrom", DEVICE_BLOCK | DEVICE_FS, 2048, "CD-ROM", NULL, cdDevOpen, NULL, cdDevClose, NULL, cdDevRead, NULL, NULL, NULL, cdDevFirst,
	cdDevNext, NULL, cdDevChdir, NULL, NULL, NULL,
};

void addCdDevice(void) {
	volumeRead = false;
	addDevice(&cdDevice);
}
