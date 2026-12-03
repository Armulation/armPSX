/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The controller port: pads read each vertical blank (InitPAD/StartPAD), and the memory cards' sector
 * reads and writes. The pad buffers' layout, the events and the patches games make to this driver
 * follow PCSX-Redux's OpenBIOS (MIT, Copyright (c) 2019-2026 PCSX-Redux authors); the transfers are
 * magPSX's own: a request runs whole at the next vertical blank, then its events. */

#include "kernel.h"

enum {
	CTRL_TXEN = 0x0001,
	CTRL_DTR = 0x0002,
	CTRL_ERRRES = 0x0010,
	CTRL_RESET = 0x0040,
	CTRL_ACKIRQ = 0x1000,
	CTRL_PORT2 = 0x2000,
	STAT_TXRDY = 0x0001,
	STAT_RXRDY = 0x0002,
};

void busyloop(int n) {
	for (volatile int i = 0; i < n; i++) {}
}

static void sioSetup(void) {
	SIO_CTRL = CTRL_RESET;
	SIO_BAUD = 2073600 / 15200;
	SIO_MODE = 13;
	SIO_CTRL = 0;
	busyloop(10);
	SIO_CTRL = CTRL_DTR;
	busyloop(10);
	SIO_CTRL = CTRL_PORT2 | CTRL_DTR;
	busyloop(10);
	SIO_CTRL = 0;
}

// One byte out and one in; with ack, false when the device doesn't acknowledge it.
static bool exchange(uint8_t out, uint8_t* in, bool ack) {
	while (!(SIO_STAT & STAT_TXRDY)) {}
	SIO_DATA = out;
	busyloop(10);
	SIO_CTRL |= CTRL_ERRRES;
	I_STAT = ~(uint32_t) IRQ_SIO;
	int wait = 0;
	while (!(SIO_STAT & STAT_RXRDY)) {
		if (++wait > 2000) return false;
	}
	*in = SIO_DATA;
	if (!ack) return true;
	// (a card acknowledges late after a sector number)
	for (wait = 0; !(I_STAT & IRQ_SIO); wait++) {
		if (wait > 0x4000) return false;
	}
	return true;
}

static void select(int port) {
	SIO_CTRL = (port ? CTRL_PORT2 : 0) | CTRL_DTR;
	(void) SIO_DATA;
	busyloop(40);
	SIO_CTRL = (port ? CTRL_PORT2 : 0) | CTRL_TXEN | CTRL_DTR | CTRL_ACKIRQ;
}

static void deselect(void) {
	SIO_CTRL = 0;
	I_STAT = ~(uint32_t) IRQ_SIO;
}

// ---- Pads

static uint8_t* padBuffers[2];
static int padSizes[2];
static uint8_t* padOutput[2];
static bool padStarted, removeClearPad, sendPad, slotKeptOnAbort;
static int clearPadAck;
static uint32_t* highPadBuffer;
static uint8_t highPads[2][0x22];

static void readPad(int port) {
	uint8_t* buf = padBuffers[port];
	if (!buf) return;
	buf[0] = 0xff;
	uint8_t in;
	select(port);
	bool ok = exchange(0x01, &in, true) && exchange(0x42, &in, true);
	uint8_t id = in;
	int halfwords = id & 0x0f;
	if (!halfwords) halfwords = 0x10;
	ok = ok && exchange(0, &in, true) && in == 0x5a;
	const uint8_t* out = sendPad ? padOutput[port] : NULL;
	for (int i = 0; ok && i < halfwords; i++) {
		uint8_t a, b;
		ok = exchange(out ? out[i * 2] : 0, &a, true);
		ok = ok && exchange(out ? out[i * 2 + 1] : 0, &b, i < halfwords - 1);
		if (2 + i * 2 + 1 < padSizes[port]) {
			buf[2 + i * 2] = a;
			buf[3 + i * 2] = b;
		}
	}
	if (ok) {
		buf[0] = 0;
		buf[1] = id;
	}
	if (!ok && slotKeptOnAbort) {
		SIO_CTRL = (port ? CTRL_PORT2 : 0) | CTRL_DTR;
		busyloop(10);
	}
	deselect();
}

static void highPadUpdate(uint16_t* out, const uint8_t* in) {
	if (in[0] || (in[1] != 0x41 && in[1] != 0x23)) return;
	*out = (uint16_t) (in[2] << 8 | in[3]);
	if (in[1] != 0x23) return;
	*out |= 0x7c7;
	if (in[5] > 0x10) *out &= ~0x40;
	if (in[6] > 0x10) *out &= ~0x80;
}

uint32_t readPadHigh(void) {
	uint32_t result=0xffffffff;
	highPadUpdate((uint16_t*)&result,highPads[0]);
	highPadUpdate((uint16_t*)&result+1,highPads[1]);
	// PAD_dr really writes to address zero when passed no output pointer.
	*(volatile uint32_t*)highPadBuffer=result;
	return result;
}

// ---- Memory card requests (B0 4Eh/4Fh, B0 4Dh): one per port, run at the next vertical blank

enum { CARD_IDLE = 1, CARD_READ = 2, CARD_WRITE = 4, CARD_INFO = 8 };

static uint8_t cardFlags[2] = { CARD_IDLE, CARD_IDLE };
static int cardDevice[2], cardSector[2], cardLast;
static uint8_t* cardBuffer[2];
static bool cardStarted, cardNewAllowed;
static bool cardPermitNew[2];
static int cardPort;

int cardTransfer(int port, int device, int op, int sector, uint8_t* buffer, uint8_t* flag, bool acceptNew) {
	uint8_t in, sum;
	select(port);
	if (!exchange((uint8_t) (0x81 + (device & 0x0f)), &in, true)) goto none;
	// (the flag comes back with the command)
	if (!exchange(op == CARD_WRITE ? 'W' : 'R', &in, true)) goto none;
	*flag = in;
	cardObserveFlag(device,in);
	if ((in & 8) && !acceptNew) { deselect(); return -2; }
	if (op==CARD_INFO) { deselect(); return 1; }
	if (!exchange(0, &in, true) || in != 0x5a) goto fail;
	if (!exchange(0, &in, true) || in != 0x5d) goto fail;
	if (!exchange((uint8_t) (sector >> 8), &in, true)) goto fail;
	if (!exchange((uint8_t) sector, &in, true)) goto fail;
	sum = (uint8_t) (sector >> 8 ^ sector);
	if (op == CARD_WRITE) {
		for (int i = 0; i < 128; i++) {
			if (!exchange(buffer[i], &in, true)) goto fail;
			sum ^= buffer[i];
		}
		if (!exchange(sum, &in, true)) goto fail;
		if (!exchange(0, &in, true) || in != 0x5c) goto fail;
		if (!exchange(0, &in, true) || in != 0x5d) goto fail;
		if (!exchange(0, &in, false) || in != 0x47) goto fail;
	} else {
		if (!exchange(0, &in, true) || in != 0x5c) goto fail;
		if (!exchange(0, &in, true) || in != 0x5d) goto fail;
		if (!exchange(0, &in, true) || in != (uint8_t) (sector >> 8)) goto fail;
		if (!exchange(0, &in, true) || in != (uint8_t) sector) goto fail;
		for (int i = 0; i < 128; i++) {
			uint8_t b;
			if (!exchange(0, &b, true)) goto fail;
			if (buffer) buffer[i] = b;
			sum ^= b;
		}
		if (!exchange(0, &in, true) || in != sum) goto fail;
		if (!exchange(0, &in, false) || in != 0x47) goto fail;
	}
	deselect();
	return 1;
fail:
	deselect();
	return -1;
none:
	deselect();
	return 0;
}

static void cardResult(int port, int spec) {
	cardFlags[port] = spec == 0x0004 ? CARD_IDLE : 0x21;
	cardLast = port;
	if (spec == 0x0004) cardDone();
	else if (spec == 0x2000) cardNewError();
	else cardFailed();
	deliverEvent(0xf0000011, (uint32_t) spec);
}

// A port's request, alternating ports each vertical blank as the retail driver does.
static void cardStep(void) {
	cardPort ^= 1;
	int port = cardPort;
	int op = cardFlags[port];
	if (op & CARD_IDLE) return;
	undeliverEvent(0xf0000011, 0x0004);
	undeliverEvent(0xf0000011, 0x8000);
	undeliverEvent(0xf0000011, 0x0100);
	undeliverEvent(0xf0000011, 0x0200);
	undeliverEvent(0xf0000011, 0x2000);

	uint8_t flag = 0;
	uint8_t scratch[128];
	int r = cardTransfer(port, cardDevice[port], op, op == CARD_INFO ? 0 : cardSector[port],
	                     op == CARD_INFO ? scratch : cardBuffer[port], &flag, cardPermitNew[port]);
	if (!r) {
		cardFlags[port] = 0x11;
		cardLast = port;
		cardTimeout();
		deliverEvent(0xf0000011, 0x0100);
		return;
	}
	if ((flag & 0x08) && !cardPermitNew[port]) {
		cardResult(port, 0x2000);
		return;
	}
	cardPermitNew[port] = false;
	cardResult(port, r > 0 ? 0x0004 : 0x8000);
}

static int cardRequest(int device, int op, int sector, uint8_t* buffer) {
	if ((uint32_t)device & ~0x13u) return 0;
	int port = (device < 0 ? device + 15 : device) >> 4 & 1;
	if (sector < 0 || sector >= 0x400) return 0;
	uint32_t sr=interruptsOff();
	if (!(cardFlags[port] & CARD_IDLE)) { interruptsBack(sr); return 0; }
	cardPermitNew[port] = cardNewAllowed;
	cardNewAllowed = false;
	cardDevice[port] = device;
	cardSector[port] = sector;
	cardBuffer[port] = buffer;
	cardFlags[port] = (uint8_t) op;
	interruptsBack(sr);
	return 1;
}

int cardReadSector(int device, int sector, uint8_t* buffer) {
	return cardRequest(device, CARD_READ, sector, buffer);
}

int cardWriteSector(int device, int sector, uint8_t* buffer) {
	return cardRequest(device, CARD_WRITE, sector, buffer);
}

int cardInfoInternal(int device) {
	return cardRequest(device, CARD_INFO, 0, NULL);
}

void cardAllowNew(void) {
	cardNewAllowed = true;
}

int cardLastPort(void) {
	return cardDevice[cardLast];
}

bool cardDriverOn(void) {
	return cardStarted;
}

int cardStatus(int port) {
	return cardFlags[port & 1];
}

int cardWait(int port) {
	volatile uint8_t* f = &cardFlags[port & 1];
	while (!(*f & CARD_IDLE) && *f != 0x11 && *f != 0x21) {}
	return *f;
}

// ---- The vertical blank's handler: the pads, then a card request

static int sioVerifier(void) {
	return (I_MASK & IRQ_VBLANK) && (I_STAT & IRQ_VBLANK);
}

static void sioHandler(int v) {
	if (padStarted) {
		readPad(0);
		readPad(1);
		if (highPadBuffer) readPadHigh();
	}
	if (!removeClearPad && clearPadAck) I_STAT = ~(uint32_t) IRQ_VBLANK;
	if (cardStarted) {
		cardTick();
		cardStep();
	}
}

static struct HandlerInfo sioInfo = { NULL, sioHandler, sioVerifier, 0 };

static void sioHook(void) {
	sioSetup();
	enterCritical();
	sysDeqIntRP(2, &sioInfo);
	sysEnqIntRP(2, &sioInfo);
	I_MASK |= IRQ_VBLANK;
	clearPadAck = 1;
	setTimerAutoAck(3, 0);
	leaveCritical();
}

int initPad(uint8_t* a, int aSize, uint8_t* b, int bSize) {
	highPadBuffer = NULL;
	padStarted = false;
	padOutput[0] = padOutput[1] = NULL;
	padBuffers[0] = a;
	padBuffers[1] = b;
	padSizes[0] = aSize;
	padSizes[1] = bSize;
	if (a) memset(a, 0, (size_t) aSize);
	if (b) memset(b, 0, (size_t) bSize);
	padStarted = true;
	return 1;
}

int startPad(void) {
	sioHook();
	I_STAT = ~(uint32_t) IRQ_VBLANK;
	return 1;
}

int stopPad(void) {
	enterCritical();
	setTimerAutoAck(3, 1);
	sysDeqIntRP(2, &sioInfo);
	leaveCritical();
	return 1;
}

int initPadHigh(uint32_t type, uint32_t* buffer) {
	if (type != 0x20000000 && type != 0x20000001) return 0;
	memset(highPads, 0xff, sizeof highPads);
	initPad(highPads[0], 0x22, highPads[1], 0x22);
	highPadBuffer = buffer;
	startPad();
	return 2;
}

int changeClearPad(int value) {
	int old = clearPadAck;
	clearPadAck = value;
	return old;
}

int initCard(int pads) {
	static bool before;
	cardPort = 0;
	cardFlags[0] = cardFlags[1] = CARD_IDLE;
	int was = before;
	before = true;
	padStarted = pads != 0;
	return was;
}

int startCard(void) {
	sioHook();
	cardStarted = true;
	return 1;
}

int stopCard(void) {
	enterCritical();
	setTimerAutoAck(3, 1);
	sysDeqIntRP(2, &sioInfo);
	cardStarted = false;
	leaveCritical();
	return 1;
}

// ---- What games' patches to this driver ask for (patches.c)

void padResume(void) {
	padStarted = true;
}

void padPause(void) {
	padStarted = false;
}

void padOutputSet(uint8_t* a, int aSize, uint8_t* b, int bSize) {
	padOutput[0] = a;
	padOutput[1] = b;
}

void patchRemoveClearPad(void) {
	removeClearPad = true;
}

void patchSendPad(void) {
	sendPad = true;
}

void patchKeepSlotOnAbort(void) {
	slotKeptOnAbort = true;
}
