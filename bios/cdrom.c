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
static bool responseHasStatus=true;
static int cdError;
static uint32_t rootLba,rootSize,dirLba,dirSize,volumeHash,volumeEpoch;
static uint32_t mediaEpoch=1;
static bool volumeRead,sawDoor;
void cdObserveStatus(uint8_t status) {
 if ((status&0x10) && !sawDoor) { mediaEpoch++; volumeRead=false; }
 sawDoor=(status&0x10)!=0;
}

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
	if (responseLength && responseHasStatus) { cdStatus = response[0]; cdObserveStatus(cdStatus); }
	if (kind==INT_ERROR && responseLength>=2) cdRecordError(response[0],response[1]);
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
	responseHasStatus=command!=0x10 && command!=0x11 && command!=0x19;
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
	if (count <= 0 || !buffer || cdAsyncBusy()) return 0;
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
	leaveCritical();
	addCdDevice();
	return ok;
}

// The CD's five events (HwCdRom: data, done, acknowledge, end, error), taken when the CD starts. Removing
// the CD closes these handles each time, also once games have been given them again.
static uint32_t cdEvents[5];
void cdForgetEvents(void) { memset(cdEvents, 0, sizeof cdEvents); }

void cdOpenEvents(void) {
	cdAsyncReset();
	cdEnqueue();
	static const uint32_t specs[5] = { 0x10, 0x20, 0x40, 0x80, 0x8000 };
	for (int i = 0; i < 5; i++) {
		if (cdEvents[i]) closeEvent(cdEvents[i]);
		cdEvents[i] = openEvent(0xf0000003, specs[i], EVENT_MODE_NO_CALLBACK, NULL);
		enableEvent(cdEvents[i]);
	}
}

int cdRemove(void) {
	cdDequeue();
	for (int i = 0; i < 5; i++) { closeEvent(cdEvents[i]); cdEvents[i] = 0; }
	return 1;
}

int cdGetStatusBlocking(void) {
 if (cdAsyncBusy()) return -1;
 uint32_t sr=interruptsOff();
 int kind=cdCommand(0x01,NULL,0);
 interruptsBack(sr);
 return kind == INT_ACK ? cdStatus : -1;
}

int cdReadSectorsBlocking(int count, uint32_t lba, void* to) {
	return cdReadSectors(lba, count, to) ? count : -1;
}

// ---- ISO 9660

static uint8_t sector[2048];

static uint32_t le32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

static bool readVolume(void) {
	if (volumeRead) return true;
	if (!cdReadSectors(16, 1, sector) || memcmp(sector + 1, "CD001", 5)) return false;
	uint32_t hash=2166136261u;
	for (unsigned i=0;i<2048;i++) hash=(hash ^ sector[i])*16777619u;
	rootLba=le32(sector+158); rootSize=le32(sector+166);
	if (hash!=volumeHash || mediaEpoch!=volumeEpoch) { dirLba=rootLba; dirSize=rootSize; }
	volumeHash=hash; volumeEpoch=mediaEpoch;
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
		if (want[i] != '?' && toupper(name[i]) != toupper(want[i])) return false;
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
			if (len < 34 || at + len > 2048 || r[32] > len - 33) return false;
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
	if (cdGetStatusBlocking()<0) { f->error=EIO; return -1; }
	volumeRead=false;
	uint32_t lba, size;
	bool directory;
	if (!lookup(path, &lba, &size, &directory) || directory) {
		f->error = ENOENT;
		return -1;
	}
	f->deviceId=mediaEpoch;
	f->lba = lba;
	f->length = size;
	f->offset = 0;
	return 0;
}

int cdDevRead(struct File* f, void* buffer, int size) {
 if (size < 0 || (size & 2047) || (f->offset & 2047) || f->offset >= f->length) {
  f->error=EINVAL; return -1;
 }
 if (cdGetStatusBlocking()<0 || f->deviceId!=mediaEpoch) { f->error=EIO; return -1; }
 if (!size) return 0;
 if (!cdReadSectors(f->lba+f->offset/2048,size/2048,buffer) || f->deviceId!=mediaEpoch) { f->error=EIO; return -1; }
 if ((uint32_t)size>f->length-f->offset) size=(int)(f->length-f->offset);
 f->offset+=(uint32_t)size;
 return size;
}

static int cdDevWrite(struct File* f,void* buffer,int size) { return 0; }

static int cdDevClose(struct File* f) {
	return 0;
}

int cdDevChdir(struct File* f, const char* path) {
	volumeRead = false;
	uint32_t lba, size;
	bool directory;
	if (!lookup(path, &lba, &size, &directory) || !directory) return 0;
	dirLba = lba;
	dirSize = size;
	return 1;
}

int cdGetLbn(const char* path) {
 uint32_t lba, size; bool directory;
 const char* colon = strchr(path, ':');
 if (colon) path=colon+1;
 return lookup(path, &lba, &size, &directory) && !directory ? (int)lba : -1;
}

static uint32_t listLba, listSize, listSector,listEpoch;
static int listAt;
static char listPattern[24];

struct DirEntry* cdDevNext(struct File* f, struct DirEntry* out) {
	if (cdGetStatusBlocking()<0 || listEpoch!=mediaEpoch) return NULL;
	while (listSector < (listSize + 2047) / 2048) {
		if (!cdReadSectors(listLba + listSector, 1, sector)) return NULL;
		while (listAt < 2048 && sector[listAt]) {
			const uint8_t* r = sector + listAt;
			if (r[0] < 34 || listAt + r[0] > 2048 || r[32] > r[0] - 33) return NULL;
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
	if (cdGetStatusBlocking()<0) return NULL;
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
	listEpoch=mediaEpoch;
	return cdDevNext(f, out);
}

static const struct Device cdDevice = {
	"cdrom", DEVICE_BLOCK | DEVICE_FS, 2048, "CD-ROM", NULL, cdDevOpen, NULL, cdDevClose, NULL, cdDevRead, cdDevWrite, NULL, NULL, cdDevFirst,
	cdDevNext, NULL, cdDevChdir, NULL, NULL, NULL,
};

void addCdDevice(void) {
	volumeRead = false;
	addDevice(&cdDevice);
}

// Audio playback belongs to the browser; it is not an invented retail A0 API.
int cdBrowserAudio(int command,int track) {
 uint32_t sr=interruptsOff(); bool ok=true;
 if (!command || command==3) {
  uint8_t mode=0; ok=cdCommand(0x0e,&mode,1)==INT_ACK;
  cdCommand(0x0c,NULL,0); // Demute.
  REG16(0xbf801d80)=REG16(0xbf801d82)=0x3fff;
  REG16(0xbf801db0)=REG16(0xbf801db2)=0x7fff;
  REG16(0xbf801daa)=0xc001;
  cdIndex(2); CD_REG(2)=0x80; CD_REG(3)=0;
  cdIndex(3); CD_REG(1)=0x80; CD_REG(2)=0; CD_REG(3)=0x20;
 }
 if (command==3) { uint8_t t=bcd(track); ok=ok && cdCommand(3,&t,1)==INT_ACK; }
 else if (command==8 || command==9) ok=cdLong((uint8_t)command,NULL,0);
 interruptsBack(sr); return ok;
}

static int unbcd(uint8_t value) {
 if ((value & 15)>9 || (value>>4)>9) return -1;
 return (value>>4)*10+(value&15);
}

int cdBrowserQuery(struct BrowserAudio* info) {
 uint32_t sr=interruptsOff();
 memset(info,0,sizeof *info);
 bool ok=cdCommand(1,NULL,0)==INT_ACK && responseLength>=1;
 info->status=cdStatus;
 if (ok) ok=cdCommand(0x13,NULL,0)==INT_ACK && responseLength>=3;
 if (ok) {
  int first=unbcd(response[1]),last=unbcd(response[2]);
  ok=first>=1 && last>=first && last<=99;
  if (ok) { info->first=first; info->last=last; }
 }
 if (ok && (info->status&0x82)==0x82 && cdCommand(0x11,NULL,0)==INT_ACK && responseLength==8) {
  int track=unbcd(response[0]),minute=unbcd(response[2]),second=unbcd(response[3]);
  if (track>=info->first && track<=info->last && minute>=0 && second>=0 && second<60) {
   info->position=true; info->track=track; info->minute=minute; info->second=second;
  }
 }
 interruptsBack(sr); return ok;
}

int cdBootMedia(void) {
 uint32_t sr=interruptsOff(); int result=-1;
 if (cdCommand(0x1a,NULL,0)==INT_ACK) {
  int kind=cdWait();
  if ((kind==INT_COMPLETE || kind==INT_ERROR) && responseLength>=3 && !(response[1]&0x40))
   result=(response[1]&0x10) && response[2]==0 ? 0 : 1;
 }
 interruptsBack(sr); return result;
}
