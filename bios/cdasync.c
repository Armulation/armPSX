/*

MIT License

Copyright (c) 2020 PCSX-Redux authors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

*/

/* Adapted for armPSX from nugget af7518f (unchanged upstream at 7210b4d).
 * See bios/NOTICE. Hardware state machine retained; shared-DMA ownership,
 * bounded auto-ack indices and atomic public requests are armPSX fixes. */
#include "kernel.h"
#include <stdatomic.h>
#define CDROM_REG0 CD_REG(0)
#define CDROM_REG1 CD_REG(1)
#define CDROM_REG2 CD_REG(2)
#define CDROM_REG3 CD_REG(3)
#define IMASK I_MASK
#define IREG I_STAT
#define SBUS_DEV5_CTRL REG32(0xbf801018)
#define SBUS_COM_CTRL REG32(0xbf801020)
#define EVENT_CDROM 0xf0000003u
#define __vector_00 (*(volatile uint32_t*)0)
#define syscall_deliverEvent deliverEvent
#define syscall_returnFromException returnFromException
#define syscall_sysEnqIntRP sysEnqIntRP
#define syscall_sysDeqIntRP sysDeqIntRP
#define enterCriticalSection enterCritical
#define leaveCriticalSection leaveCritical
struct DMARegisters { uint32_t MADR, BCR, CHCR, padding; };
#define DMA_CTRL ((volatile struct DMARegisters*)0xbf801080)
enum { DMA_CDROM=3, CDL_NOP=1, CDL_SETLOC=2, CDL_READN=6, CDL_PAUSE=9,
 CDL_INIT=10, CDL_SETMODE=14, CDL_GETTN=19, CDL_GETTD=20, CDL_READS=27 };
enum AutoAckType { CDROM_ACK_IO=0, CDROM_ACK_DMA=1 };
static void cdromUndeliverAllExceptAckAndRdy(void) {
 undeliverEvent(EVENT_CDROM,0x20); undeliverEvent(EVENT_CDROM,0x80);
 undeliverEvent(EVENT_CDROM,0x8000); undeliverEvent(EVENT_CDROM,0x100); undeliverEvent(EVENT_CDROM,0x200);
}
static void cdromUndeliverAll(void) {
 undeliverEvent(EVENT_CDROM,0x10); undeliverEvent(EVENT_CDROM,0x40);
 cdromUndeliverAllExceptAckAndRdy();
}
// Portions of the state machines are missing, because they simply don't have
// any entry point in any of the BIOS' API. It looks very obvious that the
// state machine has a lot more steps, and one can infer a bit what's going on
// by looking at the response's code, but the end result here is that none of
// this code is reachable. It's very plausible that the missing entry points
// are in all the dummy calls in the A0 table between calls 0x70 and 0x90.
// The code here still tries to faithfully reproduce what the reverse
// engineering shows, but it's very likely the compiler will cull a lot of
// this code away, due to some static variables only being read, and never
// written to. Only the states with active entry points in the API are being
// represented by name in this enum. All others are numerical.

// There seems to be a strong correlation between the actual CDRom command
// and the state's value. Sometimes, with some upper flags to denominate what
// the state chain is about.
enum CDRomState {
    GETSTATUS = 0x0001,
    SETMODE = 0x000e,
    SEEKL = 0x0015,
    SEEKP = 0x0016,
    SEEKL_SETLOC = 0x00f2,
    READN = 0x00f6,
    READS = 0x00fb,
    READ_SETMODE = 0x00fe,
    INITIALIZING = 0x0ccc,
    GOT_ERROR_AND_REINIT = 0x0ddd,
    PAUSING = 0x0fff,
    IDLE = 0xffff,
};

static unsigned s_currentState;
static unsigned s_preemptedState;
static unsigned s_gotInt3;
static unsigned s_wordsToRead;
static uint8_t *s_getStatusResponsePtr;
static int s_sectorCounter;
static int s_dmaCounter;
static uint32_t *s_readBuffer;
static uint32_t s_mode;

int cdromSeekL(uint8_t *msf) {
    // unknown states
    if ((s_currentState == 0xe6) || (s_currentState == 0xeb)) {
        if (!s_gotInt3) return 0;
    } else {
        if (s_currentState != IDLE) return 0;
    }

    if (!(CDROM_REG0 & 0x10)) return 0;
    cdromUndeliverAllExceptAckAndRdy();
    if ((s_currentState == 0xe6) || (s_currentState == 0xeb)) s_preemptedState = s_currentState;
    CDROM_REG0 = 0;
    CDROM_REG2 = msf[0];
    CDROM_REG2 = msf[1];
    CDROM_REG2 = msf[2];
    CDROM_REG1 = CDL_SETLOC;
    s_currentState = SEEKL_SETLOC;
    return 1;
}

int cdromGetStatus(uint8_t *responsePtr) {
    if (s_currentState != IDLE) return 0;
    cdromUndeliverAll();
    CDROM_REG0 = 0;
    s_currentState = GETSTATUS;
    CDROM_REG1 = CDL_NOP;
    s_getStatusResponsePtr = responsePtr;
    return 1;
}

int cdromRead(int count, void *buffer, uint32_t mode) {
    if ((s_currentState != IDLE) || (count <= 0)) return 0;

    cdromUndeliverAll();
    s_gotInt3 = 0;
    if ((mode & 0x10) == 0) {
        if ((mode & 0x20) == 0) {
            s_wordsToRead = 0x200;
        } else {
            s_wordsToRead = 0x249;
        }
    } else {
        s_wordsToRead = 0x246;
    }
    s_sectorCounter = count;
    s_dmaCounter = count;
    s_readBuffer = (uint32_t *)buffer;
    s_mode = mode;
    if ((CDROM_REG0 & 0x10) == 0) return 0;
    s_currentState = READ_SETMODE;
    CDROM_REG0 = 0;
    CDROM_REG2 = mode;
    CDROM_REG1 = CDL_SETMODE;
    return 1;
}

int cdromSetMode(uint32_t mode) {
    if (s_currentState != IDLE) return 0;
    cdromUndeliverAll();

    s_mode = mode;
    if ((CDROM_REG0 & 0x10) == 0) return 0;
    CDROM_REG0 = 0;
    CDROM_REG2 = mode;
    s_currentState = SETMODE;
    CDROM_REG1 = CDL_SETMODE;
    return 1;
}

static void setDMA(uint32_t *buffer, int amountOfWords) {
    uint32_t t = DICR;
    t &= 0xffffff;
    t |= 0x880000;
    DICR = t;

    DPCR |= 0x8000;
    DMA_CTRL[DMA_CDROM].MADR = (uintptr_t)buffer;
    DMA_CTRL[DMA_CDROM].BCR = amountOfWords | 0x10000;
    DMA_CTRL[DMA_CDROM].CHCR = 0x11000000;
}

static uint32_t *s_initialReadBuffer;

static void initiateDMA(void) {
    if (s_sectorCounter < 1) {
        if (s_sectorCounter == 0) {
            s_sectorCounter = -1;
        }
    }
    s_initialReadBuffer = s_readBuffer;
    CDROM_REG0 = 0;
    CDROM_REG0;  // throw away
    CDROM_REG3 = 0;
    CDROM_REG3;  // throw away
    CDROM_REG0 = 0;
    CDROM_REG3 = 0x80;
    SBUS_DEV5_CTRL = 0x20943;
    SBUS_COM_CTRL = 0x132c;
    s_sectorCounter--;
    setDMA(s_readBuffer, s_wordsToRead);
    s_readBuffer += s_wordsToRead;
    if (s_sectorCounter != 0) return;
    CDROM_REG0 = 0;
    CDROM_REG1 = CDL_PAUSE;
    s_currentState = PAUSING;
}

// Not sure if this is really audio related,
// because it's technically dead code.
// Some of the code might in fact be culled away
// by the compiler.
uint8_t s_audioResp[8];
static void audioResponse(uint8_t status) {
    s_audioResp[0] = status;
    s_audioResp[1] = CDROM_REG1;
    s_audioResp[2] = CDROM_REG1;
    s_audioResp[3] = CDROM_REG1;
    s_audioResp[4] = CDROM_REG1;
    s_audioResp[5] = CDROM_REG1;
    s_audioResp[6] = CDROM_REG1;
    s_audioResp[7] = CDROM_REG1;
    syscall_deliverEvent(EVENT_CDROM, 0x40);
}

static void dataReady() {
    uint8_t status = CDROM_REG1;
    cdObserveStatus(status);
    switch (s_preemptedState) {
        case READN:
        case READS:
            initiateDMA();
            return;
        case 0xe6:
        case 0xeb:
            syscall_deliverEvent(EVENT_CDROM, 0x40);
            return;
    }

    switch (s_currentState) {
        case READN:
        case READS:
            initiateDMA();
            break;
        case 0xe6:
        case 0xeb:
            syscall_deliverEvent(EVENT_CDROM, 0x40);
            break;
        case 3:
        case 4:
        case 5:
            audioResponse(status);
            break;
        default:
            syscall_deliverEvent(EVENT_CDROM, 0x200);
            break;
    }
}

static uint8_t s_err1, s_err2;
static int s_gotInt5;

static void genericErrorState() {
    CDROM_REG0 = 0;
    CDROM_REG1 = CDL_INIT;
    s_currentState = GOT_ERROR_AND_REINIT;
    s_preemptedState = IDLE;
    s_err1 = 1;
    s_err2 = 0x80;
    s_gotInt5 = 1;
}

static void setSessionResponse() {
    if (CDROM_REG0 & 0x10) {
        // request last track end state?
        s_currentState = 0xf14;
        CDROM_REG0 = 0;
        CDROM_REG2 = 0;
        CDROM_REG1 = CDL_GETTD;
    } else {
        genericErrorState();
    }
}

static int s_initializationComplete;
static uint8_t *s_idResponsePtr;

static void complete() {
    cdObserveStatus(CDROM_REG1);
    switch (s_currentState) {
        case 0x12:  // setSession?
            setSessionResponse();
            break;
        case INITIALIZING:
            s_currentState = IDLE;
            s_initializationComplete = 1;
            break;
        case 8:  // stop?
        case 9:  // pause?
        case SEEKL:
        case SEEKP:
            switch (s_preemptedState) {
                case 0xe6:
                case 0xeb:
                case 3:
                case 4:
                case 5:
                    s_preemptedState = IDLE;
                    break;
            }
            s_currentState = IDLE;
            syscall_deliverEvent(EVENT_CDROM, 0x0020);
            break;
        case 0x1a: {  // getID?
            uint8_t *const ptr = s_idResponsePtr;
            ptr[0] = CDROM_REG1;
            ptr[1] = CDROM_REG1;
            ptr[2] = CDROM_REG1;
            ptr[3] = CDROM_REG1;
            s_currentState = IDLE;
            syscall_deliverEvent(EVENT_CDROM, 0x0020);
            break;
        }
        case GOT_ERROR_AND_REINIT:
            s_gotInt5 = 0;
            s_currentState = IDLE;
            syscall_deliverEvent(EVENT_CDROM, 0x8000);
            break;
        case IDLE:
            syscall_deliverEvent(EVENT_CDROM, 0x0200);
            break;
        default:
            s_currentState = IDLE;
            syscall_deliverEvent(EVENT_CDROM, 0x0020);
            break;
    }
}

static uint8_t *s_getLocResponsePtr;

static void getLocLAck() {
    uint8_t *const ptr = s_getLocResponsePtr;
    ptr[0] = CDROM_REG1;
    ptr[1] = CDROM_REG1;
    ptr[2] = CDROM_REG1;

    /* These are volatiles, so the compiler won't cull away these reads. */
    CDROM_REG1;
    CDROM_REG1;
    CDROM_REG1;
    CDROM_REG1;

    if (s_preemptedState == IDLE) {
        s_currentState = IDLE;
    } else {
        s_currentState = s_preemptedState;
        s_preemptedState = IDLE;
    }
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static void getLocPAck() {
    s_currentState = s_preemptedState;

    /* These are volatiles, so the compiler won't cull away these reads. */
    CDROM_REG1;
    CDROM_REG1;
    CDROM_REG1;
    CDROM_REG1;

    uint8_t *const ptr = s_getLocResponsePtr;
    ptr[0] = CDROM_REG1;
    ptr[1] = CDROM_REG1;
    ptr[2] = CDROM_REG1;

    /* what ? somebody was too happy with the copy/paste here. */
    if (s_currentState == IDLE) {
        s_currentState = IDLE;
    } else {
        s_preemptedState = IDLE;
    }
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static uint8_t *s_testAckPtr;

static void testAck(uint8_t status) {
    uint8_t *const ptr = s_testAckPtr;
    uint8_t count = ptr[1];
    ptr[0] = status;

    int i = 0;
    while (--count) {
        ptr[i++ + 2] = CDROM_REG1;
    }

    s_currentState = IDLE;
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static void ack() {
    s_currentState = IDLE;
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static void getStatusAck(uint8_t status) {
    cdObserveStatus(status);
    *s_getStatusResponsePtr = status;
    s_currentState = IDLE;
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static void demuteAck(void) {
    s_currentState = s_preemptedState;
    s_preemptedState = IDLE;
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static uint8_t *s_tracksInformationPtr;
static uint8_t s_getTDtrackNum;
static uint8_t s_numberOfTracks;

static void getTDack() {
    uint8_t trackNum = s_getTDtrackNum;
    uint8_t *ptr = s_tracksInformationPtr + trackNum * 3;
    ptr[-3] = CDROM_REG1;
    ptr[-2] = CDROM_REG1;

    if (trackNum > s_numberOfTracks) {
        s_currentState = IDLE;
        syscall_deliverEvent(EVENT_CDROM, 0x0020);
        return;
    }

    if (!(CDROM_REG0 & 0x10)) {
        genericErrorState();
        return;
    }

    CDROM_REG0 = 0;
    s_getTDtrackNum++;
    CDROM_REG2 = (trackNum / 10) * 0x10 + trackNum % 10;
    s_currentState = 0x14;
    CDROM_REG1 = CDL_GETTD;
}

static uint8_t *s_getParamResultsPtr;

static void getParamAck() {
    *s_getParamResultsPtr = CDROM_REG1;
    CDROM_REG1;
    CDROM_REG1;
    CDROM_REG1;
    s_currentState = IDLE;
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static uint8_t s_firstTrack;

static void getTNack(void) {
    uint8_t v;

    uint8_t f = v = CDROM_REG1;
    s_firstTrack = (v / 0x10) * 10 + (v & 0xf);
    v = CDROM_REG1;
    s_numberOfTracks = (v / 0x10) * 10 + (v & 0xf);

    if (!(CDROM_REG0 & 0x10)) {
        s_getTDtrackNum = s_firstTrack;
        genericErrorState();
        return;
    }

    CDROM_REG0 = 0;
    s_getTDtrackNum = s_firstTrack + 1;
    CDROM_REG2 = f;
    s_currentState = 0x14;
    CDROM_REG1 = CDL_GETTD;
}

static void unlockAck() {
    s_currentState = s_preemptedState;
    s_preemptedState = IDLE;
    syscall_deliverEvent(EVENT_CDROM, 0x0020);
}

static void issueSeekAfterSetLoc(int P) {
    s_currentState = SEEKP;
    if (!P) s_currentState = SEEKL;
    CDROM_REG0 = 0;
    CDROM_REG1 = s_currentState;
}

static void readSetModeResponse() {
    CDROM_REG0 = 0;
    if (!(s_mode & 0x100)) {
        if (s_currentState == READ_SETMODE) {
            s_currentState = READN;
        } else {
            s_currentState = 0xe6;
        }
        CDROM_REG1 = CDL_READN;
    } else {
        if (s_currentState == READ_SETMODE) {
            s_currentState = READS;
        } else {
            s_currentState = 0xeb;
        }
        CDROM_REG1 = CDL_READS;
    }
}

static void chainGetTNack() {
    uint8_t *ptr = s_tracksInformationPtr;
    ptr[0] = CDROM_REG1;
    ptr[1] = CDROM_REG1;
    CDROM_REG0 = 0;
    CDROM_REG1 = CDL_GETTN;
    s_currentState = 0x13;
}

static void acknowledge() {
    switch (s_currentState) {
        case 0x10:
            getLocLAck();
            return;
        case 0x11:
            getLocPAck();
            return;
    }

    uint8_t status = CDROM_REG1;
    cdObserveStatus(status);
    switch (s_currentState) {
        case 0x19:
            testAck(status);
            break;
        case SETMODE:
        case 0x17:
            ack();
            break;
        case 3:
        case 4:
        case 5:
            s_gotInt3 = 1;
            syscall_deliverEvent(EVENT_CDROM, 0x0020);
            break;
        case GETSTATUS:
            getStatusAck(status);
            break;
        case 12:
            demuteAck();
            break;
        case 0x14:
            getTDack();
            break;
        case 15:
            getParamAck();
            break;
        case 0x13:
            getTNack();
            break;
        case 0x50:
            unlockAck();
            break;
        case READN:
        case READS:
        case 0xeb:
        case 0xe6:
            s_gotInt3 = 1;
            break;
        case 0xe2:
            issueSeekAfterSetLoc(1);
            break;
        case 0xee:
        case READ_SETMODE:
            readSetModeResponse();
            break;
        case SEEKL_SETLOC:
            issueSeekAfterSetLoc(0);
            break;
        case 0xf14:
            chainGetTNack();
            break;
        case IDLE:
            syscall_deliverEvent(EVENT_CDROM, 0x0200);
            break;
    }
}

static void end() {
    if ((s_preemptedState == READN) || (s_preemptedState == READS) || (s_currentState == READN) ||
        (s_currentState == READS)) {
        if (s_dmaCounter > 0) syscall_deliverEvent(EVENT_CDROM, 0x0080);
        if ((s_currentState == READN) || (s_currentState == READS)) {
            s_currentState = IDLE;
        } else {
            s_preemptedState = IDLE;
        }
    }

    if ((s_currentState == 0xe6) || (s_currentState == 0xeb) || (s_preemptedState == 0xe6) ||
        (s_preemptedState == 0xeb)) {
        if ((s_currentState == 0xe6) || (s_currentState == 0xeb)) {
            s_currentState = IDLE;
        } else {
            s_preemptedState = IDLE;
        }
    }

    switch (s_currentState) {
        case 3:
        case 4:
        case 5:
            syscall_deliverEvent(EVENT_CDROM, 0x0080);
            s_currentState = IDLE;
            break;
        default:
            syscall_deliverEvent(EVENT_CDROM, 0x0200);
            break;
    }
}

static uint8_t *s_getIDerrPtr;

static void discError() {
    s_err1 = CDROM_REG1;
    s_err2 = CDROM_REG1;
    cdObserveStatus(s_err1);
    switch (s_currentState) {
        case 0x1a: {
            uint8_t *const ptr = s_getIDerrPtr;
            ptr[0] = s_err1;
            ptr[1] = s_err2;
            ptr[2] = CDROM_REG1;
            ptr[3] = CDROM_REG1;
            s_preemptedState = IDLE;
            s_currentState = IDLE;
            syscall_deliverEvent(EVENT_CDROM, 0x8000);
            break;
        }
        case INITIALIZING:
            s_initializationComplete = 2;
            break;
        default:
            if (!s_gotInt5) {
                s_gotInt5 = 1;
                s_preemptedState = IDLE;
                CDROM_REG0 = 0;
                CDROM_REG1 = CDL_INIT;
                s_currentState = GOT_ERROR_AND_REINIT;
                break;
            } else {
                s_gotInt5 = 0;
                s_preemptedState = IDLE;
                s_currentState = IDLE;
                syscall_deliverEvent(EVENT_CDROM, 0x8000);
            }
            break;
    }
}

static uint32_t s_lastIREG;
static uint8_t s_irqFlags;

// Most likely a poor man's flushWriteQueue,
// but messes up the NULL pointer data,
// so we need to keep it this way.


int cdromIOVerifier() {
    if ((IMASK & IRQ_CDROM) == 0) return 0;
    s_lastIREG = IREG;
    if ((s_lastIREG & IRQ_CDROM) == 0) return 0;

    CDROM_REG0 = 1;
    s_irqFlags = CDROM_REG3;
    if (s_irqFlags & 7) {
        CDROM_REG0 = 1;
        CDROM_REG3 = 7;
        __vector_00 = 0;
        __vector_00 = 0;
        __vector_00 = 0;
        __vector_00 = 0;
    }
    if (s_irqFlags & 0x18) {
        CDROM_REG0 = 1;
        CDROM_REG3 = s_irqFlags & 0x18;
        __vector_00 = 0;
        __vector_00 = 0;
        __vector_00 = 0;
        __vector_00 = 0;
    }
    switch (s_irqFlags & 7) {
        case 1:
            dataReady();
            break;
        case 2:
            complete();
            break;
        case 3:
            acknowledge();
            break;
        case 4:
            end();
            break;
        case 5:
            discError();
            break;
    }
    return 1;
}

// This variable is always written to, never read...
// Probably a leftover from missing state machine entries.
static int s_dmaStuff;

int cdromDMAVerifier() {
    if (!(IMASK & IRQ_DMA)) return 0;
    if (!((s_lastIREG = IREG) & IRQ_DMA)) return 0;
    uint32_t dicr = DICR;
    // IRQ3 is shared by all DMA channels. Never consume another driver's IRQ.
    if (!(dicr & (1u << 27)) || s_dmaCounter <= 0) return 0;
    DICR = (dicr & 0x00ffffff) | (1u << 27);
    if (!(--s_dmaCounter)) {
        syscall_deliverEvent(EVENT_CDROM, 0x0010);
    }
    s_dmaStuff = 0;
    return 1;
}

static int s_irqAutoAck[2];

void cdromIOHandler(int v) {
    if (!s_irqAutoAck[0]) return;
    IREG = ~IRQ_CDROM;
    syscall_returnFromException();
}

void cdromDMAHandler(int v) {
    if (!s_irqAutoAck[1]) return;
    uint32_t shared = DICR;
    // DMA channels share IRQ3. Let the remaining handlers service their
    // enabled flags before acknowledging the aggregate CPU interrupt.
    if ((shared & 0x8000) || ((shared >> 24) & (shared >> 16) & 0x7f)) return;
    IREG = ~IRQ_DMA;
    syscall_returnFromException();
}

void getLastCDRomError(uint8_t *err1, uint8_t *err2) {
    *err1 = s_err1;
    *err2 = s_err2;
}

void resetAllCDRomIRQs() {
    CDROM_REG0 = 1;
    CDROM_REG3 = 0x1f;
    for (int i = 0; i < 4; i++) __vector_00 = i;
}

void enableAllCDRomIRQs() {
    CDROM_REG0 = 1;
    CDROM_REG2 = 0x1f;
}

// Same as above, probably leftover state machine.
// Only beeing written to by cdromInnerInit, and then
// never read from or written to again.
static int s_stuff;

int cdromInnerInit() {
    s_initializationComplete = 0;
    s_gotInt5 = 0;
    s_stuff = 0;
    enterCriticalSection();
    IMASK &= ~IRQ_CDROM;
    IMASK &= ~IRQ_DMA;
    IREG = ~IRQ_CDROM;
    IREG = ~IRQ_DMA;
    s_irqAutoAck[1] = 1;
    s_irqAutoAck[0] = 1;
    DPCR = 0x9099;
    uint32_t dicr = DICR;
    dicr &= 0x00ffffff;
    dicr |= 0x88000000;
    DICR = dicr;
    s_preemptedState = IDLE;
    s_currentState = INITIALIZING;
    s_dmaStuff = 0;
    s_gotInt3 = 0;
    resetAllCDRomIRQs();
    enableAllCDRomIRQs();
    IREG = ~IRQ_CDROM;
    IMASK |= IRQ_CDROM;
    IMASK |= IRQ_DMA;
    leaveCriticalSection();
    CDROM_REG0 = 0;
    CDROM_REG1 = CDL_INIT;
    // Init completes 50 to 150ms after its acknowledge (tests/cdrom/commands/cdlinit.c). A pass of
    // this loop costs about 20 cycles in PCSX-Redux, so this waits about 280ms there.
    int wait = 500000;
    while (wait-- && s_initializationComplete != 2) {
        if (s_initializationComplete == 1) return 1;
        atomic_signal_fence(memory_order_consume);
    }
    return 0;
}

int setCDRomIRQAutoAck(int type, int value) {
    if ((unsigned) type > 1) return 0;
    int old = s_irqAutoAck[type];
    s_irqAutoAck[type] = value;
    return old;
}

static struct HandlerInfo s_cdromIOHandlerInfo;
static struct HandlerInfo s_cdromDMAHandlerInfo;

void enqueueCDRomHandlers() {
    s_cdromIOHandlerInfo.next = NULL;
    s_cdromIOHandlerInfo.handler = cdromIOHandler;
    s_cdromIOHandlerInfo.verifier = cdromIOVerifier;
    syscall_sysEnqIntRP(0, &s_cdromIOHandlerInfo);
    s_cdromDMAHandlerInfo.next = NULL;
    s_cdromDMAHandlerInfo.handler = cdromDMAHandler;
    s_cdromDMAHandlerInfo.verifier = cdromDMAVerifier;
    syscall_sysEnqIntRP(0, &s_cdromDMAHandlerInfo);
}

void dequeueCDRomHandlers() {
    syscall_sysDeqIntRP(0, &s_cdromIOHandlerInfo);
    syscall_sysDeqIntRP(0, &s_cdromDMAHandlerInfo);
}

void cdAsyncReset(void) {
 s_currentState = s_preemptedState = IDLE;
 s_sectorCounter = s_dmaCounter = 0;
 s_irqAutoAck[0] = s_irqAutoAck[1] = 1;
}
int cdSeekL(const uint8_t* p) {
 if (!p) return 0;
 uint32_t sr=interruptsOff(); int r=cdromSeekL((uint8_t*)p); interruptsBack(sr); return r;
}
int cdGetStatus(uint8_t* p) {
 if (!p) return 0;
 uint32_t sr=interruptsOff(); int r=cdromGetStatus(p); interruptsBack(sr); return r;
}
int cdSetMode(uint32_t mode) {
 uint32_t sr=interruptsOff(); int r=cdromSetMode(mode); interruptsBack(sr); return r;
}
int cdRead(int count, void* dst, int mode) {
 if (!dst) return 0;
 uint32_t sr=interruptsOff(); int r=cdromRead(count,dst,(uint32_t)mode); interruptsBack(sr); return r;
}
int cdEnqueue(void) {
 uint32_t sr=interruptsOff();
 // Repeated initialization must not introduce a linked-list cycle.
 dequeueCDRomHandlers(); enqueueCDRomHandlers();
 I_MASK |= IRQ_CDROM | IRQ_DMA;
 interruptsBack(sr); return 0;
}
int cdDequeue(void) {
 uint32_t sr=interruptsOff(); dequeueCDRomHandlers(); interruptsBack(sr); return 0;
}

bool cdAsyncBusy(void) { return s_currentState!=IDLE; }
void cdRecordError(uint8_t status,uint8_t error) { s_err1=status; s_err2=error; }
