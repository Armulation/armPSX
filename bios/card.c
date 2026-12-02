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

int cardTransfer(int port, int device, int op, int sector, uint8_t* buffer, uint8_t* flag, bool acceptNew);

static struct Frame dir[2][15];
static bool dirRead[2];  // the directory above is the card's (until a new card or an error)
static int buOperation[2];  // 1 info, 2 read, 3 write, 4 directory, 0 none
static struct {
	struct File* file;
	uint8_t* data;
	int remaining;
} transfer[2];
static uint32_t generation[2][4], fileGeneration[FILES];
static bool known[2][4];
static uint8_t observedFlag[2];
static int cacheDevice[2] = { -1, -1 };
static uint32_t broken[2][20];
static int loadSector[2], loadDevice[2];
static bool loadMapBad[2];
static int autoFormat;
static uint8_t buffer[2][128];

static int portOf(int device) {
	return (device < 0 ? device + 15 : device) >> 4 & 1;
}

void cardObserveFlag(int device,uint8_t flag) {
 int port=portOf(device), unit=device & 3;
 observedFlag[port]=flag;
 if ((flag & 8) && known[port][unit]) {
  known[port][unit]=false;
  generation[port][unit]++;
  if (cacheDevice[port]==device) dirRead[port]=false;
 }
}

static void checksum(uint8_t* s) {
	uint8_t c = 0;
	for (int i = 0; i < 127; i++) c ^= s[i];
	s[127] = c;
}

// A sector moved with interrupts off (the vertical blank's pad reads would cut into it), ending with
// the card's own event as each low-level transfer does.
static bool sectorMove(int device, int op, int sector, uint8_t* data) {
	if ((uint32_t)device & ~0x13u) return false;
	uint8_t flag=0;
	int port=portOf(device);
	bool acceptNew=op!=4 || !dirRead[port];
	uint32_t sr = interruptsOff();
	bool ok = false;
	for (int tries = 0; tries < 3 && !ok; tries++) ok = cardTransfer(port, device, op, sector, data, &flag, acceptNew) > 0;
	interruptsBack(sr);
	deliverEvent(EVENT_HWCARD, ok ? 0x0004 : 0x8000);
	return ok;
}

static int mappedSector(int device, int sector) {
	int port = portOf(device);
	if (cacheDevice[port] == device) {
		for (int i = 0; i < 20; i++) if (broken[port][i] == (uint32_t) sector) return 36 + i;
	}
	return sector;
}

static void selectCard(int device) {
	int port = portOf(device);
	if (cacheDevice[port] != device) {
		dirRead[port] = false;
		cacheDevice[port] = device;
		memset(broken[port], 0xff, sizeof broken[port]);
	}
}

static bool sectorRead(int device, int sector, uint8_t* to) {
	return sectorMove(device, 2, mappedSector(device, sector), to);
}

static bool sectorWrite(int device, int sector, uint8_t* from) {
 int physical=mappedSector(device,sector), port=portOf(device);
 if (sectorMove(device,4,physical,from)) return true;
 // Never interpret removal, a changed card or formatting failure as wear.
 if (!dirRead[port] || sector<0 || sector>=1024 || (sector>=16 && sector<64)) return false;
 uint8_t probe[128];
 if (!sectorRead(device,0,probe) || probe[0]!='M' || probe[1]!='C' || !dirRead[port]) return false;
 for (int i=0;i<20;i++) {
  if (broken[port][i]!=0xffffffffu || !sectorMove(device,4,36+i,from)) continue;
  memset(probe,0,128); memcpy(probe,&sector,4); checksum(probe);
  if (!sectorMove(device,4,16+i,probe)) { dirRead[port]=false; return false; }
  // A replacement frame can itself fail. Commit the new data before retiring
  // the old mapping; failed metadata writes invalidate the cache for re-read.
  for (int j=0;j<20;j++) if (broken[port][j]==(uint32_t)sector) {
   memset(probe,0,128); memset(probe,0xff,4); checksum(probe);
   if (!sectorMove(device,4,16+j,probe)) { dirRead[port]=false; return false; }
   broken[port][j]=0xffffffffu;
  }
  broken[port][i]=(uint32_t)sector;
  return true;
 }
 return false;
}

static bool checksumValid(const uint8_t* b) {
	uint8_t sum = 0;
	for (int i = 0; i < 127; i++) sum ^= b[i];
	return sum == b[127];
}

static bool saveFrame(int device, int index);

// A first block is the commit record. Continuations are persisted first during
// allocation/erase/undelete. After interruption, its state tells us whether to
// keep the chain live or deleted. Never infer ownership from payload data.
static bool recoverDirectory(int device) {
 int port=portOf(device);
 uint32_t protected=0, target[15];
 int owner[15];
 for (int i=0;i<15;i++) { target[i]=dir[port][i].state; owner[i]=-1; }
 // Even an invalid head protects every block it references from orphan GC.
 for (int first=0;first<15;first++) {
  if (dir[port][first].state!=0x51 && dir[port][first].state!=0xa1) continue;
  uint32_t seen=0;
  for (int at=first;at>=0 && at<15 && !(seen & (1u<<at));at=dir[port][at].next) { seen|=1u<<at; protected|=1u<<at; }
 }
 for (int deleted=0;deleted<2;deleted++) for (int first=0;first<15;first++) {
  if (dir[port][first].state!=(deleted ? 0xa1u : 0x51u)) continue;
  uint32_t seen=0; int blocks=0; bool valid=true, overlap=false;
  for (int at=first;at!=-1;at=dir[port][at].next) {
   if (at<0 || at>=15 || (seen & (1u<<at))) { valid=false; break; }
   struct Frame* e=&dir[port][at];
   uint32_t role=at==first ? 1 : e->next==-1 ? 3 : 2;
   if ((e->state & 15)!=role || ((e->state & ~15u)!=0x50 && (e->state & ~15u)!=0xa0)) { valid=false; break; }
   if (owner[at]>=0) overlap=true;
   seen|=1u<<at; blocks++;
  }
  if (!valid || dir[port][first].size!=blocks*8192) continue;
  if (overlap) { if (!deleted) return false; else continue; }
  for (int at=0;at<15;at++) if (seen & (1u<<at)) {
   owner[at]=first; target[at]=(deleted ? 0xa0 : 0x50)|(dir[port][at].state & 15);
  }
 }
 for (int i=0;i<15;i++) if (!(protected & (1u<<i)) && (dir[port][i].state==0x52 || dir[port][i].state==0x53)) target[i]=0xa0;
 dirRead[port]=true;
 for (int i=0;i<15;i++) if (target[i]!=dir[port][i].state) {
  struct Frame* e=&dir[port][i]; e->state=target[i];
  if (target[i]==0xa0) { e->size=0; e->next=-1; memset(e->name,0,sizeof e->name); }
  if (!saveFrame(device,i)) return false;
 }
 return true;
}

// Reject damaged metadata before it can be used to allocate or overwrite save blocks.
static bool loadDirectory(int device) {
	int port = portOf(device);
	uint8_t* b = buffer[port];
	selectCard(device);
	dirRead[port] = false;
	// The mapping list must be loaded before directory/data reads. Its own
	// frames use physical addresses, so corrupt mappings cannot recurse.
	for (int i = 0; i < 20; i++) {
		if (!sectorMove(device, 2, 16 + i, b) || !checksumValid(b)) return false;
		uint32_t n = (uint32_t) b[0] | (uint32_t) b[1] << 8 | (uint32_t) b[2] << 16 | (uint32_t) b[3] << 24;
		if (n != 0xffffffffu && (n >= 1024 || (n >= 16 && n < 56))) return false;
		for (int j = 0; j < i; j++) if (n != 0xffffffffu && broken[port][j] == n) return false;
		broken[port][i] = n;
	}
	if (!sectorRead(device, 0, b) || b[0] != 'M' || b[1] != 'C') return false;
	// The write-test acknowledges a fresh card before publishing this cache.
	if ((observedFlag[port]&8) && !sectorMove(device,4,63,b)) return false;
	for (int i = 0; i < 15; i++) {
		if (!sectorRead(device, i + 1, (uint8_t*) &dir[port][i]) || !checksumValid((uint8_t*) &dir[port][i])) return false;
	}
	if (!recoverDirectory(device)) { dirRead[port]=false; return false; }
	known[port][device & 3]=true;
	return true;
}

static bool format(int device) __attribute__((section(".romtext.card"), long_call));

// The card checked (its first sector) and its directory read when it isn't yet.
static bool checkCard(int device) {
	selectCard(device);
	int port = portOf(device);
	uint8_t* b = buffer[port];
 if (!dirRead[port]) {
  if (loadDirectory(device)) return true;
  if (!sectorMove(device,2,0,b) || b[0]=='M' || b[1]=='C') return false;
  return autoFormat && format(device);
 }
 if (!sectorRead(device,0,b) || b[0]!='M' || b[1]!='C') { dirRead[port]=false; return false; }
 return dirRead[port] || loadDirectory(device);
}

static bool saveFrame(int device, int index) {
	struct Frame* f = &dir[portOf(device)][index];
	checksum((uint8_t*) f);
	if (!sectorWrite(device,index+1,(uint8_t*)f)) { dirRead[portOf(device)]=false; return false; }
	return true;
}

static bool format(int device) {
	selectCard(device);
	int port = portOf(device);
	generation[port][device & 3]++;
	memset(broken[port], 0xff, sizeof broken[port]);
	dirRead[port] = false;
	uint8_t* b = buffer[port];
	// Invalidate the header first. An interrupted format must remain visibly
	// unformatted, rather than advertising a partially rewritten filesystem.
	memset(b, 0, 128);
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
	// Publish the valid signature only once all directory/map frames exist.
	if (!sectorWrite(device, 0, b)) return false;
	dirRead[port] = true;
	known[port][device & 3]=true;
	return true;
}

// ---- Low-level completions (A0 A7h-AAh): a card call the unit made ends with its event

static void unitEnd(int port, uint32_t spec) {
	struct File* completed=transfer[port].file;
	uint32_t fd=completed ? completed->fd : 0;
	if (spec != 0x0004) {
		dirRead[port] = false;
		if (transfer[port].file) transfer[port].file->error = EBUSY;
	}
	transfer[port].file = NULL;
	loadSector[port] = 0;
	buOperation[port] = 0;
	if (completed && spec==4) deliverFileDone(fd);
	else deliverEvent(EVENT_SWCARD, spec);
}

static int sectorOf(int port,int first,uint32_t offset);
static void fileSectorDone(int port);
static void directorySectorDone(int port);

void cardDone(void) {
	int port = portOf(cardLastPort());
	if (buOperation[port] == 2 || buOperation[port] == 3) fileSectorDone(port);
	else if (buOperation[port] == 1) unitEnd(port, 0x0004);
	else if (buOperation[port] == 4) directorySectorDone(port);
}

void cardFailed(void) {
	int port = portOf(cardLastPort());
	if (buOperation[port]==3 && transfer[port].file) {
  struct File* f=transfer[port].file;
  int sector=sectorOf(port,(int)f->lba,f->offset);
  if (sector>=0 && sectorWrite((int)f->deviceId,sector,transfer[port].data)) { fileSectorDone(port); return; }
 }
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
	resetCardEvents();
	buOperation[port] = 1;
	int r = cardInfoInternal(device);
	if (!r) buOperation[port] = 0;
	return r != 0;
}

// Directory loads run through the same alternating-port IRQ queue as raw
// requests. No synchronous reads or artificial completion countdown.
static volatile uint32_t ticks;
void cardTick(void) { ticks++; }

static bool directorySectorStart(int port) {
 int n=loadSector[port], device=loadDevice[port];
 if (n==-2) { cardAllowNew(); return cardInfoInternal(device); }
 if (n==-1) { cardAllowNew(); return cardWriteSector(device,63,buffer[port]); }
 int physical=n<20 ? n+16 : n==20 ? mappedSector(device,0) : mappedSector(device,n-20);
 return cardReadSector(device,physical,buffer[port]);
}

static void directorySectorDone(int port) {
 int n=loadSector[port]; uint8_t* b=buffer[port];
 if (n==-2) { loadSector[port]=(observedFlag[port]&8) ? -1 : 0; }
 else if (n==-1) { loadSector[port]=0; }
 else if (n<20) {
  if (!checksumValid(b)) loadMapBad[port]=true;
  uint32_t v=(uint32_t)b[0]|(uint32_t)b[1]<<8|(uint32_t)b[2]<<16|(uint32_t)b[3]<<24;
  if (v!=0xffffffffu && (v>=1024 || (v>=16 && v<56))) { loadMapBad[port]=true; v=0xffffffffu; }
  for (int i=0;i<n;i++) if (v!=0xffffffffu && broken[port][i]==v) loadMapBad[port]=true;
  broken[port][n]=v; loadSector[port]++;
 } else if (n==20) {
  if (b[0]!='M' || b[1]!='C') {
   if (!autoFormat || !format(loadDevice[port])) { unitEnd(port,0x2000); return; }
   loadMapBad[port]=false;
  }
  if (loadMapBad[port]) { unitEnd(port,0x8000); return; }
  loadSector[port]=21;
 } else {
  if (!checksumValid(b)) { unitEnd(port,0x8000); return; }
  memcpy(&dir[port][n-21],b,128);
  if (++loadSector[port]==36) {
   if (!recoverDirectory(loadDevice[port])) { unitEnd(port,0x8000); return; }
   known[port][loadDevice[port]&3]=true; unitEnd(port,4); return;
  }
 }
 if (!directorySectorStart(port)) unitEnd(port,0x8000);
}

int cardLoad(int device) {
	int port = portOf(device);
	uint32_t sr = interruptsOff();
	if (buOperation[port] || !(cardStatus(port) & 1)) { interruptsBack(sr); return 0; }
	selectCard(device);
	dirRead[port] = false;
	memset(broken[port], 0xff, sizeof broken[port]);
	resetCardEvents();
	loadDevice[port] = device;
	loadSector[port] = -2;
	loadMapBad[port]=false;
	memset(buffer[port],0,128); buffer[port][0]='M'; buffer[port][1]='C'; checksum(buffer[port]);
	buOperation[port] = 4;
	cardAllowNew();
	if (!directorySectorStart(port)) { buOperation[port] = 0; interruptsBack(sr); return 0; }
	interruptsBack(sr);
	return 1;
}

int cardWriteTest(int device) {
	int port = portOf(device);
	if (buOperation[port]) return 0;
	selectCard(device);
	if (!sectorRead(device, 0, buffer[port])) return 0;
	cardAllowNew();
	return sectorWrite(device, 63, buffer[port]);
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

// Card filenames are case-sensitive, unlike ISO names. Only enumeration
// accepts '*'; '?' is also documented for open/erase/rename/undelete.
static bool cardNameMatch(const char* pattern,const char* name,bool listing) {
 for (int i=0;i<20;i++) {
  char p=pattern[i], c=name[i];
  if (listing && p=='*') return true;
  if (!p) return !c;
  if (!c || (p!='?' && p!=c)) return false;
 }
 return !pattern[20] || (listing && pattern[20]=='*');
}

static int findFile(int port, const char* name) {
	for (int i = 0; i < 15; i++) {
		if (dir[port][i].state == 0x51 && cardNameMatch(name,dir[port][i].name,false)) return i;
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

static bool validChain(int port,int first) {
 uint32_t seen=0; int blocks=0;
 for (int i=first;i!=-1;i=dir[port][i].next) {
  if (i<0 || i>=15 || (seen & (1u<<i))) return false;
  struct Frame* e=&dir[port][i];
  uint32_t expected=i==first ? 0x51 : e->next==-1 ? 0x53 : 0x52;
  if (e->state!=expected) return false;
  seen|=1u<<i; blocks++;
 }
 return blocks && dir[port][first].size==blocks*8192;
}

int __attribute__((section(".romtext.card"))) busOpen(struct File* f, const char* name, int mode) {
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
		}
		// Commit the first block only after every continuation exists on-card.
		for (unsigned i=blocks;i-->0;) if (!saveFrame((int)f->deviceId,free[i])) { f->error=EIO; return -1; }
		found = free[0];
	} else if (found < 0) {
		f->error = ENOENT;
		return -1;
	}
	if (!validChain(port,found)) { f->error=EIO; return -1; }
	if (f->fd<FILES) fileGeneration[f->fd]=generation[port][f->deviceId & 3];
	f->lba = (uint32_t) found;
	f->length = (uint32_t) dir[port][found].size;
	f->offset = 0;
	return 0;
}

static bool fileSectorStart(int port) {
	struct File* f = transfer[port].file;
	int device = (int) f->deviceId;
	int sector = sectorOf(port, (int) f->lba, f->offset);
	sector = mappedSector(device, sector);
	if (sector < 0) return false;
	return buOperation[port] == 3 ? cardWriteSector(device, sector, transfer[port].data) : cardReadSector(device, sector, transfer[port].data);
}

static void fileSectorDone(int port) {
	struct File* f = transfer[port].file;
	f->offset += 128;
	transfer[port].data += 128;
	transfer[port].remaining -= 128;
	if (!transfer[port].remaining) {
		unitEnd(port, 0x0004);
	} else if (!fileSectorStart(port)) unitEnd(port, 0x8000);
}

static int __attribute__((section(".romtext.card"), long_call)) busTransfer(struct File* f, uint8_t* data, int size, bool write) {
	int port = portOf((int) f->deviceId);
	if (buOperation[port]) { f->error = EBUSY; return -1; }
	if (!checkCard((int) f->deviceId) || (f->fd<FILES && fileGeneration[f->fd]!=generation[port][f->deviceId & 3])) { f->error = EIO; return -1; }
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

int busRead(struct File* f, void* data, int size) {
	return busTransfer(f, data, size, false);
}

int busWrite(struct File* f, void* data, int size) {
	return busTransfer(f, data, size, true);
}

int busClose(struct File* f) {
	// Do not let a recycled FCB redirect an in-flight save into a different file.
	if (transfer[portOf((int) f->deviceId)].file == f) { f->error = EBUSY; return -1; }
	return 0;
}

int __attribute__((section(".romtext.card"))) busErase(struct File* f, const char* name) {
	int port = portOf((int) f->deviceId);
	if (buOperation[port] || !checkCard((int) f->deviceId)) return 0;
	int i = findFile(port, name);
	if (i < 0) { f->error=ENOENT; return 0; }
	// Validate the complete chain before modifying it; malformed loops must not
	// hang the BIOS or partially erase a different file.
	uint32_t visited = 0;
	for (int at = i; at != -1; at = dir[port][at].next) {
		if (at < 0 || at >= 15 || (visited & (1u << at))) return 0;
		if (at != i && dir[port][at].state != 0x52 && dir[port][at].state != 0x53) return 0;
		visited |= 1u << at;
	}
	// The head remains live until the delete commits. A reload can roll back
	// any mixed continuation states left by a failed or interrupted write.
	for (int at=0;at<15;at++) if (at!=i && (visited & (1u<<at))) {
		dir[port][at].state=(dir[port][at].state & 15)|0xa0;
		if (!saveFrame((int)f->deviceId,at)) { f->error=EIO; return 0; }
	}
	dir[port][i].state=0xa1;
	if (!saveFrame((int)f->deviceId,i)) { f->error=EIO; return 0; }

	return 1;
}

int busFormat(struct File* f) {
	if (buOperation[portOf((int) f->deviceId)]) return 0;
	return format((int) f->deviceId);
}

int busRename(struct File* from, const char* oldName, struct File* to, const char* newName) {
	if (from->deviceId != to->deviceId) return 0;
	int port = portOf((int) from->deviceId);
	if (buOperation[port] || !checkCard((int) from->deviceId)) return 0;
	int i = findFile(port, oldName);
	if (i < 0) { from->error=ENOENT; return 0; }
	if (findFile(port,newName)>=0) { from->error=EEXIST; return 0; }
	memset(dir[port][i].name, 0, sizeof dir[port][i].name);
	strncpy(dir[port][i].name, newName, 20);
	return saveFrame((int) from->deviceId, i);
}

int busUndelete(struct File* f, const char* name) {
	int device = (int) f->deviceId, port = portOf(device);
	if (buOperation[port] || !checkCard(device)) { f->error = EIO; return 0; }
	if (findFile(port, name) >= 0) { f->error = EEXIST; return 0; }
	int first = -1;
	for (int i = 0; i < 15; i++) if (dir[port][i].state == 0xa1 && cardNameMatch(name,dir[port][i].name,false)) { first = i; break; }
	if (first < 0) { f->error = ENOENT; return 0; }
	uint32_t seen = 0;
	int blocks = 0;
	for (int at = first; at != -1; at = dir[port][at].next) {
		if (at < 0 || at >= 15 || (seen & (1u << at))) { f->error = EIO; return 0; }
		struct Frame* e = &dir[port][at];
		uint32_t expected = at == first ? 0xa1 : e->next == -1 ? 0xa3 : 0xa2;
		if (e->state != expected) { f->error = EIO; return 0; }
		seen |= 1u << at;
		blocks++;
	}
	if (dir[port][first].size != blocks * 8192) { f->error = EIO; return 0; }
	for (int i=0;i<15;i++) if (i!=first && (seen & (1u<<i))) {
		dir[port][i].state=0x50|(dir[port][i].state & 15);
		if (!saveFrame(device,i)) { f->error=EIO; return 0; }
	}
	dir[port][first].state=0x51;
	if (!saveFrame(device,first)) { f->error=EIO; return 0; }
	return 1;
}

int cardClearError(struct File* f) { f->error = 0; return 0; }

static int listPort, listNext;
static char listPattern[24];

struct DirEntry* busNext(struct File* f, struct DirEntry* out) {
	if (buOperation[listPort] || !checkCard((int)f->deviceId)) return NULL;
	for (; listNext < 15; listNext++) {
		struct Frame* e = &dir[listPort][listNext];
		if (e->state != (findMode ? 0xa1 : 0x51) || !cardNameMatch(listPattern,e->name,true)) continue;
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

struct DirEntry* busFirst(struct File* f, const char* pattern, struct DirEntry* out) {
	listPort = portOf((int) f->deviceId);
	if (buOperation[listPort] || !checkCard((int) f->deviceId)) return NULL;
	strncpy(listPattern, pattern && *pattern ? pattern : "*", sizeof listPattern - 1);
	listNext = 0;
	return busNext(f, out);
}

static const struct Device busDevice = {
	"bu", DEVICE_BLOCK | DEVICE_FS | 0x04, 128, "MEMORY CARD", NULL, busOpen, NULL, busClose, NULL, busRead, busWrite, busErase, busUndelete,
	busFirst, busNext, busFormat, NULL, busRename, NULL, NULL,
};

void addCardDevice(void) {
	addDevice(&busDevice);
}

// _bu_init: each card's header read, written to sector 3Fh when the card is flagged new (never written
// since it went in, which the write clears), then its directory and broken-sector list (sectors 1-35)
// read, the ports taking turns at each vertical blank. It returns when that is done, as retail
// consoles do (about 75 frames).
enum { BU_INIT_SPINS = 2000000 };  // some twenty frames of this loop with no step

int busInit(void) {
 uint32_t sr;
 __asm__ volatile("mfc0 %0,$12" : "=r"(sr));
 if (!(sr&1)) return 0;
 cardLoad(0); cardLoad(0x10);
 // The wait is the card driver's, a step each vertical blank: none without StartCARD, and it ends if
 // the blanks stop coming (a game's own handler taking them). The loads go on when the driver does.
 if (!cardDriverOn()) return 0;
 uint32_t at=ticks, spins=0;
 while (*(volatile int*)&buOperation[0] || *(volatile int*)&buOperation[1]) {
  if (ticks!=at) { at=ticks; spins=0; }
  else if (++spins>BU_INIT_SPINS) return 0;
 }
 for (at=ticks, spins=0; ticks-at<2;) if (++spins>BU_INIT_SPINS) break;
 return 0;
}
