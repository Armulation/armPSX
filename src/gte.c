/* arqPSX: Mednafen's gte.cpp converted to C (static state, no save states yet). */
/******************************************************************************/
/* Mednafen Sony PS1 Emulation Module                                         */
/******************************************************************************/
/* gte.cpp:
**  Copyright (C) 2011-2016 Mednafen Team
**
** This program is free software; you can redistribute it and/or
** modify it under the terms of the GNU General Public License
** as published by the Free Software Foundation; either version 2
** of the License, or (at your option) any later version.
**
** This program is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
** GNU General Public License for more details.
**
** You should have received a copy of the GNU General Public License
** along with this program; if not, write to the Free Software Foundation, Inc.,
** 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
*/

#if defined(__GNUC__) && !defined(__clang__)
 #pragma GCC optimize ("no-unroll-loops,no-peel-loops")
#endif

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "psx.h"
#include "pgxp/pgxp_main.h"
#include "pgxp/pgxp_gte.h"

#define MIN_U32(a, b) ((uint32_t) (a) < (uint32_t) (b) ? (uint32_t) (a) : (uint32_t) (b))
static inline uint32_t lzcount32(uint32_t v) { return v ? __builtin_clz(v) : 32; }

/* Notes:

 AVSZ3/AVSZ4:
	OTZ is MAC0 >> 12
	OTZ overflow/underflow flag is set in an overflow condition even if MAC0 == 0.
	sf field bit has no effect?

 FLAG register:
	Bits present mask: 0xfffff000

	Checksum bit can't be directly set, it's apparently calculated like (bool)(FLAGS & 0x7f87e000)

	Instructions effectively clear it 0 at start. (todo: test "invalid" instructions)

 X/Y FIFO [3] register write pushes a copy down to [2]

*/



typedef struct
{
 int16_t MX[3][3];
 int16_t dummy;
} gtematrix;


typedef struct
{
 union
 {
  struct
  {
   uint8_t R;
   uint8_t G;
   uint8_t B;
   uint8_t CD;
  };
  uint8_t Raw8[4];
 };
} gtergb;

typedef struct
{
 int16_t X;
 int16_t Y;
} gtexy;

static uint32_t CR[32];
static uint32_t FLAGS;	// Temporary for instruction execution, copied into CR[31] at end of instruction execution.

typedef union
{
 gtematrix All[4];
 int32_t Raw[4][5];	// Don't read from this(Raw[][]), only write(and when writing, if running on a big-endian platform, swap the upper 16-bits with the lower 16-bits)
 int16_t Raw16[4][10];

 struct
 {
  gtematrix Rot;
  gtematrix Light;
  gtematrix Color;
  gtematrix AbbyNormal;
 };
} Matrices_t;

static Matrices_t Matrices;

static union
{
 int32_t All[4][4];	// Really only [4][3], but [4] to ease address calculation.
  
 struct
 {
  int32_t T[4];
  int32_t B[4];
  int32_t FC[4];
  int32_t Null[4];
 };
} CRVectors;

static int32_t OFX;
static int32_t OFY;
static uint16_t H;
static int16_t DQA;
static int32_t DQB;
 
static int16_t ZSF3;
static int16_t ZSF4;


// Begin DR
static int16_t Vectors[3][4];
static gtergb RGB;
static uint16_t OTZ;

static int16_t IR[4];

#define IR0 IR[0]
#define IR1 IR[1]
#define IR2 IR[2]
#define IR3 IR[3]

static gtexy XY_FIFO[4];
static uint16_t Z_FIFO[4];
static gtergb RGB_FIFO[3];
static int32_t MAC[4];
static uint32_t LZCS;
static uint32_t LZCR;

static uint32_t Reg23;
// end DR

static inline uint8_t Sat5(int16_t cc)
{
 if(cc < 0)
  cc = 0;
 if(cc > 0x1F)
  cc = 0x1F;
 return(cc);
}

//
// Newton-Raphson division table.  (Initialized at startup; do NOT save in save states!)
//
static uint8_t DivTable[0x100 + 1];
static inline uint32_t CalcRecip(uint16_t divisor)
{
 int32_t x = (0x101 + DivTable[(((divisor & 0x7FFF) + 0x40) >> 7)]);
 int32_t tmp = (((int32_t)divisor * -x) + 0x80) >> 8;
 int32_t tmp2 = ((x * (131072 + tmp)) + 0x80) >> 8;

 return(tmp2);
}

void GTE_Init(void)
{
 for(uint32_t divisor = 0x8000; divisor < 0x10000; divisor += 0x80)
 {
  uint32_t xa = 512;

  for(unsigned i = 1; i < 5; i++)
  {
   xa = (xa * (1024 * 512 - ((divisor >> 7) * xa))) >> 18;
  }

  DivTable[(divisor >> 7) & 0xFF] = ((xa + 1) >> 1) - 0x101;
  //printf("%04x, %02x\n", divisor, ((xa + 1) >> 1) - 0x101);
 }

 //
 // To avoid a bounds limiting if statement in the emulation code:
 DivTable[0x100] = DivTable[0xFF];
}

void GTE_Power(void)
{
 memset(CR, 0, sizeof(CR));
 //memset(DR, 0, sizeof(DR));

 memset(Matrices.All, 0, sizeof(Matrices.All));
 memset(CRVectors.All, 0, sizeof(CRVectors.All));
 OFX = 0;
 OFY = 0;
 H = 0;
 DQA = 0;
 DQB = 0;
 ZSF3 = 0;
 ZSF4 = 0;


 memset(Vectors, 0, sizeof(Vectors));
 memset(&RGB, 0, sizeof(RGB));
 OTZ = 0;
 IR0 = 0;
 IR1 = 0;
 IR2 = 0;
 IR3 = 0;

 memset(XY_FIFO, 0, sizeof(XY_FIFO));
 memset(Z_FIFO, 0, sizeof(Z_FIFO));
 memset(RGB_FIFO, 0, sizeof(RGB_FIFO));
 memset(MAC, 0, sizeof(MAC));
 LZCS = 0;
 LZCR = 0;

 Reg23 = 0;
}

// TODO: Don't save redundant state, regarding CR cache variables


void GTE_WriteCR(unsigned int which, uint32_t value)
{
 static const uint32_t mask_table[32] = {
	/* 0x00 */
	0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0x0000FFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,

	/* 0x08 */
	0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0x0000FFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,

	/* 0x10 */
	0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0x0000FFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,

	/* 0x18 */
	0xFFFFFFFF, 0xFFFFFFFF, 0x0000FFFF, 0x0000FFFF, 0xFFFFFFFF, 0x0000FFFF, 0x0000FFFF, 0xFFFFFFFF
 };

 //PSX_WARNING("[GTE] Write CR %d, 0x%08x", which, value);

 value &= mask_table[which];

 CR[which] = value | (CR[which] & ~mask_table[which]);

 if(which < 24)
 {
  int we = which >> 3;
  which &= 0x7;

  if(which >= 5)
   CRVectors.All[we][which - 5] = value;
  else
  {
   #ifdef MSB_FIRST
   Matrices.Raw[we][which] = (value << 16) | (value >> 16);
   #else
   Matrices.Raw[we][which] = value;
   #endif
  }
  return;
 }

 switch(which)
 {
  case 24:
	OFX = value;
	break;

  case 25:
	OFY = value;
	break;

  case 26:
	H = value;
	break;

  case 27:
	DQA = value;
	break;

  case 28:
	DQB = value;
	break;

  case 29:
	ZSF3 = value;
	break;

  case 30:
	ZSF4 = value;
	break;

  case 31:
	CR[31] = (value & 0x7ffff000) | ((value & 0x7f87e000) ? (1 << 31) : 0);
	break;
 }
}

uint32_t GTE_ReadCR(unsigned int which)
{
 uint32_t ret = 0;

 switch(which)
 {
  default:
	ret = CR[which];
	if(which == 4 || which == 12 || which == 20)
	 ret = (int16_t)ret;
	break;

  case 24:
	ret = OFX;
	break;

  case 25:
	ret = OFY;
	break;

  case 26:
	ret = (int16_t)H;
	break;

  case 27:
	ret = (int16_t)DQA;
	break;

  case 28:
	ret = DQB;
	break;

  case 29:
	ret = (int16_t)ZSF3;
	break;

  case 30:
	ret = (int16_t)ZSF4;
	break;

  case 31:
	ret = CR[31];
	break;
 }

 return(ret);
}

void GTE_WriteDR(unsigned int which, uint32_t value)
{
 switch(which & 0x1F)
 {
  case 0:
	Vectors[0][0] = value;
	Vectors[0][1] = value >> 16;
	break;

  case 1:
	Vectors[0][2] = value;
	break;

  case 2:
	Vectors[1][0] = value;
	Vectors[1][1] = value >> 16;
	break;

  case 3:
	Vectors[1][2] = value;
	break;

  case 4:
	Vectors[2][0] = value;
	Vectors[2][1] = value >> 16;
	break;

  case 5:
	Vectors[2][2] = value;
	break;

  case 6:
	RGB.R = value >> 0;
	RGB.G = value >> 8;
	RGB.B = value >> 16;
	RGB.CD = value >> 24;
	break;

  case 7:
	OTZ = value;
	break;

  case 8:
	IR0 = value;
	break;

  case 9:
	IR1 = value;
	break;

  case 10:
	IR2 = value;
	break;

  case 11:
	IR3 = value;
	break;

  case 12:
	XY_FIFO[0].X = value;
	XY_FIFO[0].Y = value >> 16;
	break;

  case 13:
	XY_FIFO[1].X = value;
	XY_FIFO[1].Y = value >> 16;
	break;

  case 14:
	XY_FIFO[2].X = value;
	XY_FIFO[2].Y = value >> 16;
	XY_FIFO[3].X = value;
	XY_FIFO[3].Y = value >> 16;
	break;

  case 15:
	XY_FIFO[3].X = value;
	XY_FIFO[3].Y = value >> 16;

	XY_FIFO[0] = XY_FIFO[1];
	XY_FIFO[1] = XY_FIFO[2];
	XY_FIFO[2] = XY_FIFO[3];
	break;

  case 16:
	Z_FIFO[0] = value;
	break;

  case 17:
	Z_FIFO[1] = value;
	break;

  case 18:
	Z_FIFO[2] = value;
	break;

  case 19:
	Z_FIFO[3] = value;
	break;

  case 20:
	RGB_FIFO[0].R = value;
	RGB_FIFO[0].G = value >> 8;
	RGB_FIFO[0].B = value >> 16;
	RGB_FIFO[0].CD = value >> 24;
	break;

  case 21:
	RGB_FIFO[1].R = value;
	RGB_FIFO[1].G = value >> 8;
	RGB_FIFO[1].B = value >> 16;
	RGB_FIFO[1].CD = value >> 24;
	break;

  case 22:
	RGB_FIFO[2].R = value;
	RGB_FIFO[2].G = value >> 8;
	RGB_FIFO[2].B = value >> 16;
	RGB_FIFO[2].CD = value >> 24;
	break;

  case 23:
	Reg23 = value;
	break;

  case 24:
	MAC[0] = value;
	break;

  case 25:
	MAC[1] = value;
	break;

  case 26:
	MAC[2] = value;
	break;

  case 27:
	MAC[3] = value;
	break;

  case 28:
	IR1 = ((value >> 0) & 0x1F) << 7;
	IR2 = ((value >> 5) & 0x1F) << 7;
	IR3 = ((value >> 10) & 0x1F) << 7;
	break;

  case 29:	// Read-only
	break;

  case 30:
	LZCS = value;
	LZCR = lzcount32(value ^ ((int32_t)value >> 31));
	break;

  case 31:	// Read-only
	break;
 }
}

// Where the recompiler can write control register `which` with two stores of the word as it is: the
// register itself (the return value) and the matrix, vector or value GTE_Instruction reads (*second).
// NULL: GTE_WriteCR does more.
uint32_t* GTE_ControlPlace(unsigned int which, void** second)
{
 which &= 0x1F;
 if(which < 24 && (which & 7) != 4)
  *second = (which & 7) >= 5 ? (void*)&CRVectors.All[which >> 3][(which & 7) - 5] : (void*)&Matrices.Raw[which >> 3][which & 7];
 else if(which == 24 || which == 25 || which == 28)
  *second = which == 24 ? (void*)&OFX : which == 25 ? (void*)&OFY : (void*)&DQB;
 else
  return NULL;
 return &CR[which];
}

// Where the recompiler can move data register `which` to or from with one load or store, and how
// (*how): the word as it is, or a halfword read sign- or zero-extended and written cut short; data
// register 14 is written to two places a word apart. NULL: GTE_ReadDR or GTE_WriteDR does more.
void* GTE_DataPlace(unsigned int which, bool write, int* how)
{
 which &= 0x1F;
 *how = GTE_MOVE_32;
 if(which < 6)
 {
  if(which & 1) *how = GTE_MOVE_S16;
  return &Vectors[which >> 1][(which & 1) * 2];
 }
 switch(which)
 {
  case 6: return &RGB;
  case 7: *how = GTE_MOVE_U16; return &OTZ;
  case 8: case 9: case 10: case 11: *how = GTE_MOVE_S16; return &IR[which - 8];
  case 12: case 13: return &XY_FIFO[which - 12];
  case 14: if(write) *how = GTE_MOVE_32_TWICE; return &XY_FIFO[2];
  case 15: return write ? NULL : &XY_FIFO[3];
  case 16: case 17: case 18: case 19: *how = GTE_MOVE_U16; return &Z_FIFO[which - 16];
  case 20: case 21: case 22: return &RGB_FIFO[which - 20];
  case 23: return &Reg23;
  case 24: case 25: case 26: case 27: return &MAC[which - 24];
  case 30: return write ? NULL : &LZCS;
  case 31: return write ? NULL : &LZCR;
 }
 return NULL;
}

uint32_t GTE_ReadDR(unsigned int which)
{
 uint32_t ret = 0;

 switch(which & 0x1F)
 {
  case 0:
	ret = (uint16_t)Vectors[0][0] | ((uint16_t)Vectors[0][1] << 16);
	break;

  case 1:
	ret = (int16_t)Vectors[0][2];
	break;

  case 2:
	ret = (uint16_t)Vectors[1][0] | ((uint16_t)Vectors[1][1] << 16);
	break;

  case 3:
	ret = (int16_t)Vectors[1][2];
	break;

  case 4:
	ret = (uint16_t)Vectors[2][0] | ((uint16_t)Vectors[2][1] << 16);
	break;

  case 5:
	ret = (int16_t)Vectors[2][2];
	break;

  case 6:
	ret = RGB.R | (RGB.G << 8) | (RGB.B << 16) | (RGB.CD << 24);
	break;

  case 7:
	ret = (uint16_t)OTZ;
	break;

  case 8:
	ret = (int16_t)IR0;
	break;

  case 9:
	ret = (int16_t)IR1;
	break;

  case 10:
	ret = (int16_t)IR2;
	break;

  case 11:
	ret = (int16_t)IR3;
	break;

  case 12:
	ret = (uint16_t)XY_FIFO[0].X | ((uint16_t)XY_FIFO[0].Y << 16);
	break;

  case 13:
	ret = (uint16_t)XY_FIFO[1].X | ((uint16_t)XY_FIFO[1].Y << 16);
	break;

  case 14:
	ret = (uint16_t)XY_FIFO[2].X | ((uint16_t)XY_FIFO[2].Y << 16);
	break;

  case 15:
	ret = (uint16_t)XY_FIFO[3].X | ((uint16_t)XY_FIFO[3].Y << 16);
	break;

  case 16:
	ret = (uint16_t)Z_FIFO[0];
	break;

  case 17:
	ret = (uint16_t)Z_FIFO[1];
	break;

  case 18:
	ret = (uint16_t)Z_FIFO[2];
	break;

  case 19:
	ret = (uint16_t)Z_FIFO[3];
	break;

  case 20:
	ret = RGB_FIFO[0].R | (RGB_FIFO[0].G << 8) | (RGB_FIFO[0].B << 16) | (RGB_FIFO[0].CD << 24);
	break;

  case 21:
	ret = RGB_FIFO[1].R | (RGB_FIFO[1].G << 8) | (RGB_FIFO[1].B << 16) | (RGB_FIFO[1].CD << 24);
	break;

  case 22:
	ret = RGB_FIFO[2].R | (RGB_FIFO[2].G << 8) | (RGB_FIFO[2].B << 16) | (RGB_FIFO[2].CD << 24);
	break;

  case 23:
	ret = Reg23;
	break;

  case 24:
	ret = MAC[0];
	break;

  case 25:
	ret = MAC[1];
	break;

  case 26:
	ret = MAC[2];
	break;

  case 27:
	ret = MAC[3];
	break;

  case 28:
  case 29:
	ret = Sat5(IR1 >> 7) | (Sat5(IR2 >> 7) << 5) | (Sat5(IR3 >> 7) << 10);
	break;

  case 30:
	ret = LZCS;
	break;

  case 31:
	ret = LZCR;
	break;
 }
 return(ret);
}

#define sign_x_to_s64(_bits, _value) (((int64_t)((uint64_t)(_value) << (64 - _bits))) >> (64 - _bits))
// (A_MV, F and Lm_B: one unsigned range test for the usual value in range, then which way it's out)
static inline int64_t A_MV(unsigned which, int64_t value)
{
 if((uint64_t)value + (1ULL << 43) < (1ULL << 44))
  return value;

 if(value >= (1LL << 43))
  FLAGS |= 1 << (30 - which);
 else
  FLAGS |= 1 << (27 - which);

 return sign_x_to_s64(44, value);
}

// Whether a vector added in (<< 12) to three products of 16-bit values keeps every sum within 44
// bits, so that A_MV would neither flag nor change any of them.
static inline bool SmallVector(const int32_t *crv)
{
 return (uint32_t)crv[0] + (1U << 30) < (1U << 31) && (uint32_t)crv[1] + (1U << 30) < (1U << 31) &&
        (uint32_t)crv[2] + (1U << 30) < (1U << 31);
}

static inline int64_t F(int64_t value)
{
 if((uint64_t)value + 0x80000000ULL > 0xFFFFFFFFULL)
 {
  if(value < -2147483648LL)
   FLAGS |= 1 << 15;
  else
   FLAGS |= 1 << 16;
 }
 return(value);
}


static inline int16_t Lm_B(unsigned int which, int32_t value, int lm)
{
 int32_t low = -32768 + (lm << 15);

 if((uint32_t)value - (uint32_t)low > (uint32_t)(32767 - low))
 {
  FLAGS |= 1 << (24 - which);
  value = value < low ? low : 32767;
 }

 return(value);
}


static inline int16_t Lm_B_PTZ(unsigned int which, int32_t value, int32_t ftv_value, int lm)
{
 int32_t tmp = lm << 15;

 if(ftv_value < -32768)
 {
  FLAGS |= 1 << (24 - which);
 }

 if(ftv_value > 32767)
 {
  FLAGS |= 1 << (24 - which);
 }

 if(value < (-32768 + tmp))
 {
  value = -32768 + tmp;
 }

 if(value > 32767)
 {
  value = 32767;
 }

 return(value);
}

static inline uint8_t Lm_C(unsigned int which, int32_t value)
{
 if(value & ~0xFF)
 {
  // Set flag here
  FLAGS |= 1 << (21 - which);	// Tested with GPF

  if(value < 0)
   value = 0;

  if(value > 255)
   value = 255;
 }

 return(value);
}

static inline int32_t Lm_D(int32_t value, int unchained)
{
 // Not sure if we should have it as int64_t, or just chain on to and special case when the F flags are set.
 if(!unchained)
 {
  if(FLAGS & (1 << 15))
  {
   FLAGS |= 1 << 18;
   return(0);
  }

  if(FLAGS & (1 << 16))
  {
   FLAGS |= 1 << 18;
   return(0xFFFF);
  }
 }

 if(value < 0)
 {
  // Set flag here
  value = 0;
  FLAGS |= 1 << 18;	// Tested with AVSZ3
 }
 else if(value > 65535)
 {
  // Set flag here.
  value = 65535;
  FLAGS |= 1 << 18;	// Tested with AVSZ3
 }

 return(value);
}

static inline int32_t Lm_G(unsigned int which, int32_t value)
{
 if(value < -1024)
 {
  // Set flag here
  value = -1024;
  FLAGS |= 1 << (14 - which);
 }

 if(value > 1023)
 {
  // Set flag here.
  value = 1023;
  FLAGS |= 1 << (14 - which);
 }

 return(value);
}

// limit to 4096, not 4095
static inline int32_t Lm_H(int32_t value)
{
 if(value < 0)
 {
  value = 0;
  FLAGS |= 1 << 12;
 }

 if(value > 4096)
 {
  value = 4096;
  FLAGS |= 1 << 12;
 }

 return(value);
}

static inline void MAC_to_RGB_FIFO(void)
{
 RGB_FIFO[0] = RGB_FIFO[1];
 RGB_FIFO[1] = RGB_FIFO[2];
 RGB_FIFO[2].R = Lm_C(0, MAC[1] >> 4);
 RGB_FIFO[2].G = Lm_C(1, MAC[2] >> 4);
 RGB_FIFO[2].B = Lm_C(2, MAC[3] >> 4);
 RGB_FIFO[2].CD = RGB.CD;
}


static inline void MAC_to_IR(int lm)
{
 IR1 = Lm_B(0, MAC[1], lm);
 IR2 = Lm_B(1, MAC[2], lm);
 IR3 = Lm_B(2, MAC[3], lm);
}

static inline void MultiplyMatrixByVector(const gtematrix *matrix, const int16_t *v, const int32_t *crv, uint32_t sf, int lm)
{
 unsigned i;
 const bool small = SmallVector(crv);

 for(i = 0; i < 3; i++)
 {
  int64_t tmp;
  int32_t mulr[3];

  tmp = (uint64_t)(int64_t)crv[i] << 12;

  if(matrix == &Matrices.AbbyNormal)
  {
   if(i == 0)
   {
    mulr[0] = -((RGB.R << 4) * v[0]);
    mulr[1] = (RGB.R << 4) * v[1];
    mulr[2] = IR0 * v[2];
   }
   else
   {
    mulr[0] = (int16_t)CR[i] * v[0];
    mulr[1] = (int16_t)CR[i] * v[1];
    mulr[2] = (int16_t)CR[i] * v[2];
   }
  }
  else
  {
   mulr[0] = matrix->MX[i][0] * v[0];
   mulr[1] = matrix->MX[i][1] * v[1];
   mulr[2] = matrix->MX[i][2] * v[2];
  }

  tmp = small ? tmp + mulr[0] : A_MV(i, tmp + mulr[0]);
  if(crv == CRVectors.FC)
  {
   Lm_B(i, tmp >> sf, false);
   tmp = 0;
  }

  if(small)
   tmp += (int64_t)mulr[1] + mulr[2];
  else
  {
   tmp = A_MV(i, tmp + mulr[1]);
   tmp = A_MV(i, tmp + mulr[2]);
  }

  MAC[1 + i] = tmp >> sf;
 }


 MAC_to_IR(lm);
}


// (precise_z_acc: the Z accumulator before >> 12 and saturation, for PGXP; Beetle PSX's gte.c)
static inline void MultiplyMatrixByVector_PT(const gtematrix *matrix, const int16_t *v, const int32_t *crv, uint32_t sf, int lm, int64_t *precise_z_acc)
{
 int64_t tmp[3];
 unsigned i;
 const bool small = SmallVector(crv);

 for(i = 0; i < 3; i++)
 {
  int32_t mulr[3];

  tmp[i] = (uint64_t)(int64_t)crv[i] << 12;

  mulr[0] = matrix->MX[i][0] * v[0];
  mulr[1] = matrix->MX[i][1] * v[1];
  mulr[2] = matrix->MX[i][2] * v[2];

  if(small)
   tmp[i] += (int64_t)mulr[0] + mulr[1] + mulr[2];
  else
  {
   tmp[i] = A_MV(i, tmp[i] + mulr[0]);
   tmp[i] = A_MV(i, tmp[i] + mulr[1]);
   tmp[i] = A_MV(i, tmp[i] + mulr[2]);
  }

  MAC[1 + i] = tmp[i] >> sf;
 }

 IR1 = Lm_B(0, MAC[1], lm);
 IR2 = Lm_B(1, MAC[2], lm);
 //printf("FTV: %08x %08x\n", crv[2], (uint32_t)(tmp[2] >> 12));
 IR3 = Lm_B_PTZ(2, MAC[3], tmp[2] >> 12, lm);

 Z_FIFO[0] = Z_FIFO[1];
 Z_FIFO[1] = Z_FIFO[2];
 Z_FIFO[2] = Z_FIFO[3];
 Z_FIFO[3] = Lm_D(tmp[2] >> 12, true);

 *precise_z_acc = tmp[2];
}


#define DECODE_FIELDS							\
 const uint32_t sf __attribute__((unused)) = (instr & (1 << 19)) ? 12 : 0;		\
 const uint32_t mx __attribute__((unused)) = (instr >> 17) & 0x3;			\
 const uint32_t v_i = (instr >> 15) & 0x3;				\
 const int32_t* cv __attribute__((unused)) = CRVectors.All[(instr >> 13) & 0x3];	\
 const int lm __attribute__((unused)) = (instr >> 10) & 1;			\
 int16_t v[3] __attribute__((unused));					\
 if(v_i == 3)							\
 {								\
  v[0] = IR1;							\
  v[1] = IR2;							\
  v[2] = IR3;							\
 }								\
 else								\
 {								\
  v[0] = Vectors[v_i][0];					\
  v[1] = Vectors[v_i][1];					\
  v[2] = Vectors[v_i][2];					\
 }


static inline int32_t SQR(uint32_t instr)
{
 DECODE_FIELDS;

 MAC[1] = ((IR1 * IR1) >> sf);
 MAC[2] = ((IR2 * IR2) >> sf);
 MAC[3] = ((IR3 * IR3) >> sf);

 MAC_to_IR(lm);

 return(5);
}

static inline int32_t MVMVA(uint32_t instr)
{
 DECODE_FIELDS;

 MultiplyMatrixByVector(&Matrices.All[mx], v, cv, sf, lm);

 return(8);
}

static inline unsigned CountLeadingZeroU16(uint16_t val)
{
 return val ? (unsigned)__builtin_clz(val) - 16 : 16;
}

static inline uint32_t Divide(uint32_t dividend, uint32_t divisor)
{
 //if((Z_FIFO[3] * 2) > H)
 if((divisor * 2) > dividend)
 {
  unsigned shift_bias = CountLeadingZeroU16(divisor);

  dividend <<= shift_bias;
  divisor <<= shift_bias;

  return MIN_U32(0x1FFFF, ((uint64_t)dividend * CalcRecip(divisor | 0x8000) + 32768) >> 16);
 }
 else
 {
  FLAGS |= 1 << 17;
  return 0x1FFFF;
 }
}

// arqPSX's widescreen hack: screen X scaled by this (Q16), 0 for off (Beetle PSX's)
static int32_t widescreenQ16;

void GTE_SetWidescreen(int32_t aspect_q16)
{
 widescreenQ16 = aspect_q16;
}

static inline float float_clamp(float v, float lo, float hi)
{
 return v < lo ? lo : v > hi ? hi : v;
}

static inline float pgxp_precise_z(int64_t acc)
{
 float z = (float)((double)acc * (1.0 / 4096.0));
 return z > H / 2.f ? z : H / 2.f;
}

static inline float pgxp_precise_h_div_sz(float precise_z)
{
 if (precise_z > 0.0f)
  return (float)H / precise_z;
 return (float)0x1FFFF / 65536.0f;
}

// The precise (sub-pixel) position PGXP keeps (Beetle PSX's gte.c)
static __attribute__((noinline, cold)) void TransformXYPrecise(int64_t precise_z_acc)
{
 float precise_z = pgxp_precise_z(precise_z_acc);
 float precise_h_div_sz = pgxp_precise_h_div_sz(precise_z);
 float fofx = ((float)OFX / (float)(1 << 16));
 float fofy = ((float)OFY / (float)(1 << 16));
 float aspect = widescreenQ16 ? (float)widescreenQ16 / 65536.0f : 1.0f;
 float precise_x = fofx + ((float)IR1 * precise_h_div_sz) * aspect;
 float precise_y = fofy + ((float)IR2 * precise_h_div_sz);
 uint32_t value;
 memcpy(&value, &XY_FIFO[3], sizeof(value));
 precise_x = float_clamp(precise_x, -0x400, 0x3ff);
 precise_y = float_clamp(precise_y, -0x400, 0x3ff);
 PGXP_pushSXYZ2f(precise_x, precise_y, precise_z, value);
}

static inline __attribute__((always_inline)) void TransformXY(int64_t h_div_sz, int64_t precise_z_acc)
{
 if (widescreenQ16)
  MAC[0] = F((int64_t)OFX + ((IR1 * h_div_sz * widescreenQ16) >> 16)) >> 16;
 else
  MAC[0] = F((int64_t)OFX + IR1 * h_div_sz) >> 16;
 XY_FIFO[3].X = Lm_G(0, MAC[0]);

 MAC[0] = F((int64_t)OFY + IR2 * h_div_sz) >> 16;
 XY_FIFO[3].Y = Lm_G(1, MAC[0]);

 XY_FIFO[0] = XY_FIFO[1];
 XY_FIFO[1] = XY_FIFO[2];
 XY_FIFO[2] = XY_FIFO[3];

 if (PGXP_GetModes())
  TransformXYPrecise(precise_z_acc);
}

static inline void TransformDQ(int64_t h_div_sz)
{
 MAC[0] = F((int64_t)DQB + DQA * h_div_sz);
 IR0 = Lm_H(((int64_t)DQB + DQA * h_div_sz) >> 12);
}

static inline int32_t RTPS(uint32_t instr)
{
 DECODE_FIELDS;
 int64_t h_div_sz;
 int64_t precise_z_acc;

 MultiplyMatrixByVector_PT(&Matrices.Rot, Vectors[0], CRVectors.T, sf, lm, &precise_z_acc);
 h_div_sz = Divide(H, Z_FIFO[3]);

 TransformXY(h_div_sz, precise_z_acc);
 TransformDQ(h_div_sz);

 return(15);
}

static inline int32_t RTPT(uint32_t instr)
{
 DECODE_FIELDS;
 int i;

 // With a small translation (see SmallVector), MultiplyMatrixByVector_PT's work with the matrix and
 // the vector kept at hand for the three vertices (stores to the registers could otherwise be stores
 // to the matrix, as far as a compiler knows, so it would fetch them again for each).
 if(SmallVector(CRVectors.T))
 {
  const int32_t t0 = CRVectors.T[0], t1 = CRVectors.T[1], t2 = CRVectors.T[2];
  const gtematrix m = Matrices.Rot;

  for(i = 0; i < 3; i++)
  {
   const int32_t v0 = Vectors[i][0], v1 = Vectors[i][1], v2 = Vectors[i][2];
   int64_t z;

   MAC[1] = ((int64_t)t0 * 4096 + (int64_t)(m.MX[0][0] * v0) + (m.MX[0][1] * v1) + (m.MX[0][2] * v2)) >> sf;
   MAC[2] = ((int64_t)t1 * 4096 + (int64_t)(m.MX[1][0] * v0) + (m.MX[1][1] * v1) + (m.MX[1][2] * v2)) >> sf;
   z = (int64_t)t2 * 4096 + (int64_t)(m.MX[2][0] * v0) + (m.MX[2][1] * v1) + (m.MX[2][2] * v2);
   MAC[3] = z >> sf;

   IR1 = Lm_B(0, MAC[1], lm);
   IR2 = Lm_B(1, MAC[2], lm);
   IR3 = Lm_B_PTZ(2, MAC[3], z >> 12, lm);

   Z_FIFO[0] = Z_FIFO[1];
   Z_FIFO[1] = Z_FIFO[2];
   Z_FIFO[2] = Z_FIFO[3];
   Z_FIFO[3] = Lm_D(z >> 12, true);

   int64_t h_div_sz = Divide(H, Z_FIFO[3]);

   TransformXY(h_div_sz, z);

   if(i == 2)
    TransformDQ(h_div_sz);
  }

  return(23);
 }

 for(i = 0; i < 3; i++)
 {
  int64_t h_div_sz;
  int64_t precise_z_acc;

  MultiplyMatrixByVector_PT(&Matrices.Rot, Vectors[i], CRVectors.T, sf, lm, &precise_z_acc);
  h_div_sz = Divide(H, Z_FIFO[3]);

  TransformXY(h_div_sz, precise_z_acc);

  if(i == 2)
   TransformDQ(h_div_sz);
 }

 return(23);
}

static inline void NormColor(uint32_t sf, int lm, uint32_t v)
{
 int16_t tmp_vector[3];

 MultiplyMatrixByVector(&Matrices.Light, Vectors[v], CRVectors.Null, sf, lm);

 tmp_vector[0] = IR1; tmp_vector[1] = IR2; tmp_vector[2] = IR3;
 MultiplyMatrixByVector(&Matrices.Color, tmp_vector, CRVectors.B, sf, lm);

 MAC_to_RGB_FIFO();
}

static inline int32_t NCS(uint32_t instr)
{
 DECODE_FIELDS;

 NormColor(sf, lm, 0);

 return(14);
}

static int32_t NCT(uint32_t instr)
{
 DECODE_FIELDS;
 int i;

 for(i = 0; i < 3; i++)
  NormColor(sf, lm, i);

 return(30);
}

static inline void NormColorColor(uint32_t v, uint32_t sf, int lm)
{
 int16_t tmp_vector[3];

 MultiplyMatrixByVector(&Matrices.Light, Vectors[v], CRVectors.Null, sf, lm);

 tmp_vector[0] = IR1; tmp_vector[1] = IR2; tmp_vector[2] = IR3;
 MultiplyMatrixByVector(&Matrices.Color, tmp_vector, CRVectors.B, sf, lm);

 MAC[1] = ((RGB.R << 4) * IR1) >> sf;
 MAC[2] = ((RGB.G << 4) * IR2) >> sf;
 MAC[3] = ((RGB.B << 4) * IR3) >> sf;

 MAC_to_IR(lm);

 MAC_to_RGB_FIFO();
}

static inline int32_t NCCS(uint32_t instr)
{
 DECODE_FIELDS;

 NormColorColor(0, sf, lm);
 return(17);
}


static inline int32_t NCCT(uint32_t instr)
{
 int i;
 DECODE_FIELDS;

 for(i = 0; i < 3; i++)
  NormColorColor(i, sf, lm);

 return(39);
}

static inline void DepthCue(int mult_IR123, int RGB_from_FIFO, uint32_t sf, int lm)
{
 int32_t RGB_temp[3];
 int32_t IR_temp[3] = { IR1, IR2, IR3 };
 int i;

 //assert(sf);

 if(RGB_from_FIFO)
 {
  RGB_temp[0] = RGB_FIFO[0].R << 4;
  RGB_temp[1] = RGB_FIFO[0].G << 4;
  RGB_temp[2] = RGB_FIFO[0].B << 4;
 }
 else
 {
  RGB_temp[0] = RGB.R << 4;
  RGB_temp[1] = RGB.G << 4;
  RGB_temp[2] = RGB.B << 4;
 }

 if(mult_IR123)
 {
  for(i = 0; i < 3; i++)
  {
   MAC[1 + i] = A_MV(i, ((int64_t)((uint64_t)(int64_t)CRVectors.FC[i] << 12) - RGB_temp[i] * IR_temp[i])) >> sf;
   MAC[1 + i] = A_MV(i, (RGB_temp[i] * IR_temp[i] + IR0 * Lm_B(i, MAC[1 + i], false))) >> sf;
  }
 }
 else
 {
  for(i = 0; i < 3; i++)
  {
   MAC[1 + i] = A_MV(i, ((int64_t)((uint64_t)(int64_t)CRVectors.FC[i] << 12) - (int32_t)((uint32_t)RGB_temp[i] << 12))) >> sf;
   MAC[1 + i] = A_MV(i, ((int64_t)((uint64_t)(int64_t)RGB_temp[i] << 12) + IR0 * Lm_B(i, MAC[1 + i], false))) >> sf;
  }
 }

 MAC_to_IR(lm);

 MAC_to_RGB_FIFO();
}


static inline int32_t DCPL(uint32_t instr)
{
 DECODE_FIELDS;

 DepthCue(true, false, sf, lm);

 return(8);
}


static inline int32_t DPCS(uint32_t instr)
{
 DECODE_FIELDS;

 DepthCue(false, false, sf, lm);

 return(8);
}

static inline int32_t DPCT(uint32_t instr)
{
 int i;
 DECODE_FIELDS;

 for(i = 0; i < 3; i++)
 {
  DepthCue(false, true, sf, lm);
 }

 return(17);
}

static inline int32_t INTPL(uint32_t instr)
{
 DECODE_FIELDS;

 // With a small far color (see SmallVector), no sum reaches 44 bits, and each fits 32 bits as MAC keeps it
 if(SmallVector(CRVectors.FC))
 {
  const int32_t ir0 = IR0, ir1 = IR1, ir2 = IR2, ir3 = IR3;
  const int32_t d1 = sf ? CRVectors.FC[0] - ir1 : (int32_t)((uint32_t)(CRVectors.FC[0] - ir1) << 12);
  const int32_t d2 = sf ? CRVectors.FC[1] - ir2 : (int32_t)((uint32_t)(CRVectors.FC[1] - ir2) << 12);
  const int32_t d3 = sf ? CRVectors.FC[2] - ir3 : (int32_t)((uint32_t)(CRVectors.FC[2] - ir3) << 12);

  MAC[1] = (ir1 * 4096 + ir0 * Lm_B(0, d1, false)) >> sf;
  MAC[2] = (ir2 * 4096 + ir0 * Lm_B(1, d2, false)) >> sf;
  MAC[3] = (ir3 * 4096 + ir0 * Lm_B(2, d3, false)) >> sf;

  MAC_to_IR(lm);

  MAC_to_RGB_FIFO();

  return(8);
 }

 MAC[1] = A_MV(0, ((int64_t)((uint64_t)(int64_t)CRVectors.FC[0] << 12) - (int32_t)((uint32_t)(int32_t)IR1 << 12))) >> sf;
 MAC[2] = A_MV(1, ((int64_t)((uint64_t)(int64_t)CRVectors.FC[1] << 12) - (int32_t)((uint32_t)(int32_t)IR2 << 12))) >> sf;
 MAC[3] = A_MV(2, ((int64_t)((uint64_t)(int64_t)CRVectors.FC[2] << 12) - (int32_t)((uint32_t)(int32_t)IR3 << 12))) >> sf;

 MAC[1] = A_MV(0, ((int64_t)((uint64_t)(int64_t)IR1 << 12) + IR0 * Lm_B(0, MAC[1], false)) >> sf);
 MAC[2] = A_MV(1, ((int64_t)((uint64_t)(int64_t)IR2 << 12) + IR0 * Lm_B(1, MAC[2], false)) >> sf);
 MAC[3] = A_MV(2, ((int64_t)((uint64_t)(int64_t)IR3 << 12) + IR0 * Lm_B(2, MAC[3], false)) >> sf);

 MAC_to_IR(lm);

 MAC_to_RGB_FIFO();

 return(8);
}


static inline void NormColorDepthCue(uint32_t v, uint32_t sf, int lm)
{
 int16_t tmp_vector[3];

 MultiplyMatrixByVector(&Matrices.Light, Vectors[v], CRVectors.Null, sf, lm);

 tmp_vector[0] = IR1; tmp_vector[1] = IR2; tmp_vector[2] = IR3;
 MultiplyMatrixByVector(&Matrices.Color, tmp_vector, CRVectors.B, sf, lm);

 DepthCue(true, false, sf, lm);
}

static inline int32_t NCDS(uint32_t instr)
{
 DECODE_FIELDS;

 NormColorDepthCue(0, sf, lm);

 return(19);
}

static inline int32_t NCDT(uint32_t instr)
{
 int i;
 DECODE_FIELDS;

 for(i = 0; i < 3; i++)
 {
  NormColorDepthCue(i, sf, lm);
 }

 return(44);
}

static inline int32_t CC(uint32_t instr)
{
 DECODE_FIELDS;
 int16_t tmp_vector[3];

 tmp_vector[0] = IR1; tmp_vector[1] = IR2; tmp_vector[2] = IR3;
 MultiplyMatrixByVector(&Matrices.Color, tmp_vector, CRVectors.B, sf, lm);

 MAC[1] = ((RGB.R << 4) * IR1) >> sf;
 MAC[2] = ((RGB.G << 4) * IR2) >> sf;
 MAC[3] = ((RGB.B << 4) * IR3) >> sf;

 MAC_to_IR(lm);

 MAC_to_RGB_FIFO();

 return(11);
}

static inline int32_t CDP(uint32_t instr)
{
 DECODE_FIELDS;
 int16_t tmp_vector[3];

 tmp_vector[0] = IR1; tmp_vector[1] = IR2; tmp_vector[2] = IR3;
 MultiplyMatrixByVector(&Matrices.Color, tmp_vector, CRVectors.B, sf, lm);

 DepthCue(true, false, sf, lm);

 return(13);
}

static inline int32_t NCLIP(uint32_t instr)
{
 DECODE_FIELDS;

 MAC[0] = F( (int64_t)(XY_FIFO[0].X * (XY_FIFO[1].Y - XY_FIFO[2].Y)) + (XY_FIFO[1].X * (XY_FIFO[2].Y - XY_FIFO[0].Y)) + (XY_FIFO[2].X * (XY_FIFO[0].Y - XY_FIFO[1].Y))
	  );

 // PGXP's culling: the precise vertices' winding when they're known (Beetle PSX's gte.c)
 if (PGXP_GetModes() & PGXP_NCLIP_IMPL)
 {
  uint32_t v0, v1, v2;
  memcpy(&v0, &XY_FIFO[0], sizeof(v0));
  memcpy(&v1, &XY_FIFO[1], sizeof(v1));
  memcpy(&v2, &XY_FIFO[2], sizeof(v2));
  if (PGXP_NCLIP_valid(v0, v1, v2))
   MAC[0] = PGXP_NCLIP_preserve_magnitude(MAC[0], PGXP_NCLIP_sign());
 }

 return(8);
}

static inline int32_t AVSZ3(uint32_t instr)
{
 DECODE_FIELDS;

 MAC[0] = F(((int64_t)ZSF3 * (Z_FIFO[1] + Z_FIFO[2] + Z_FIFO[3])));

 OTZ = Lm_D(MAC[0] >> 12, false);

 return(5);
}

static inline int32_t AVSZ4(uint32_t instr)
{
 DECODE_FIELDS;

 MAC[0] = F(((int64_t)ZSF4 * (Z_FIFO[0] + Z_FIFO[1] + Z_FIFO[2] + Z_FIFO[3])));

 OTZ = Lm_D(MAC[0] >> 12, false);

 return(5);
}


// -32768 * -32768 - 32767 * -32768 = 2147450880
// (2 ^ 31) - 1 =		      2147483647
static inline int32_t OP(uint32_t instr)
{
 DECODE_FIELDS;

 MAC[1] = ((Matrices.Rot.MX[1][1] * IR3) - (Matrices.Rot.MX[2][2] * IR2)) >> sf;
 MAC[2] = ((Matrices.Rot.MX[2][2] * IR1) - (Matrices.Rot.MX[0][0] * IR3)) >> sf;
 MAC[3] = ((Matrices.Rot.MX[0][0] * IR2) - (Matrices.Rot.MX[1][1] * IR1)) >> sf;

 MAC_to_IR(lm);

 return(6);
}

static inline int32_t GPF(uint32_t instr)
{
 DECODE_FIELDS;

 MAC[1] = (IR0 * IR1) >> sf;
 MAC[2] = (IR0 * IR2) >> sf;
 MAC[3] = (IR0 * IR3) >> sf;

 MAC_to_IR(lm);

 MAC_to_RGB_FIFO();

 return(5);
}

static inline int32_t GPL(uint32_t instr)
{
 DECODE_FIELDS;

 MAC[1] = A_MV(0, (int64_t)((uint64_t)(int64_t)MAC[1] << sf) + (IR0 * IR1)) >> sf;
 MAC[2] = A_MV(1, (int64_t)((uint64_t)(int64_t)MAC[2] << sf) + (IR0 * IR2)) >> sf;
 MAC[3] = A_MV(2, (int64_t)((uint64_t)(int64_t)MAC[3] << sf) + (IR0 * IR3)) >> sf;

 MAC_to_IR(lm);

 MAC_to_RGB_FIFO();

 return(5);
}

/*

---------------------------------------------------------------------------------------------
| 24 23 22 21 20 | 19 | 18 17 | 16 15 | 14 13 | 12  11 | 10 | 9  8  7  6 | 5  4  3  2  1  0 |
|-------------------------------------------------------------------------------------------|
|    (unused)    | sf |  mx   |   v   |   cv  |(unused)| lm |  (unused)  |     opcode       |
---------------------------------------------------------------------------------------------
 (unused) = unused, ignored

 sf = shift 12

 mx = matrix selection

 v = source vector

 cv = add vector(translation/back/far color(bugged)/none)

 (unused) = unused, ignored

 lm = limit negative results to 0

 (unused) = unused, ignored

 opcode = operation code 
*/

int32_t GTE_Instruction(uint32_t instr)
{
 const unsigned code = instr & 0x3F;
 int32_t ret = 1;

 FLAGS = 0;

 switch(code)
 {
  default: 
	   break;

  case 0x00:	// alternate?
  case 0x01:
	ret = RTPS(instr);
	break;

/*
  case 0x02:	// UNSTABLE?
	break;

  case 0x03:	// UNSTABLE?
	break;

  case 0x04:	// Probably simple with v,cv,sf,mx,lm ignored.  Same calculation as 0x3B?
	break;

  case 0x05:	// UNSTABLE?
	break;
*/

  case 0x06:
	ret = NCLIP(instr);
	break;

/*
  case 0x07:	// UNSTABLE?
	break;

  case 0x08:	// UNSTABLE?
	break;

  case 0x09:	// UNSTABLE?
	break;

  case 0x0A:	// UNSTABLE?
	break;

  case 0x0B:	// UNSTABLE?
	break;

*/

  case 0x0C:
	ret = OP(instr);
	break;

/*
  case 0x0D:	// UNSTABLE?
	break;

  case 0x0E:	// UNSTABLE?
	break;

  case 0x0F:	// UNSTABLE?
	break;
*/

  case 0x10:
	ret = DPCS(instr);
	break;

  case 0x11:
	ret = INTPL(instr);
	break;

  case 0x12:
	ret = MVMVA(instr);
	break;

  case 0x13:
	ret = NCDS(instr);
	break;

  case 0x14:
	ret = CDP(instr);
	break;


/*
  case 0x15:	// does one push on RGB FIFO, what else...
	break;
*/

  case 0x16:
	ret = NCDT(instr);
	break;

/*
  case 0x17:	// PARTIALLY UNSTABLE(depending on sf or v or cv or mx or lm???), similar behavior under some conditions to 0x16?
	break;

  case 0x18:
	break;

  case 0x19:
	break;
*/

  // case 0x1A handled next to case 0x29

  case 0x1B:
	ret = NCCS(instr);
	break;

  case 0x1C:
	ret = CC(instr);
	break;

/*
  case 0x1D:
	break;
*/

  case 0x1E:
	ret = NCS(instr);
	break;

/*
  case 0x1F:
	break;
*/

  case 0x20:
	ret = NCT(instr);
	break;
/*
  case 0x21:
	break;

  case 0x22:	// UNSTABLE?
	break;

  case 0x23:
	break;

  case 0x24:
	break;

  case 0x25:
	break;

  case 0x26:
	break;

  case 0x27:
	break;
*/

  case 0x28:
	ret = SQR(instr);
	break;

  case 0x1A:	// Alternate for 0x29?
  case 0x29:
	ret = DCPL(instr);
	break;

  case 0x2A:
	ret = DPCT(instr);
	break;

/*
  case 0x2B:
	break;

  case 0x2C:
	break;
*/

  case 0x2D:
	ret = AVSZ3(instr);
	break;

  case 0x2E:
	ret = AVSZ4(instr);
	break;

/*
  case 0x2F:	// UNSTABLE?
	break;
*/

  case 0x30:
	ret = RTPT(instr);
	break;

/*
  case 0x31:	// UNSTABLE?
	break;

  case 0x32:	// UNSTABLE?
	break;

  case 0x33:	// UNSTABLE?
	break;

  case 0x34:	// UNSTABLE?
	break;

  case 0x35:	// UNSTABLE?
	break;

  case 0x36:	// UNSTABLE?
	break;

  case 0x37:	// UNSTABLE?
	break;

  case 0x38:
	break;

  case 0x39:	// Probably simple with v,cv,sf,mx,lm ignored.
	break;

  case 0x3A:	// Probably simple with v,cv,sf,mx,lm ignored.
	break;

  case 0x3B:	// Probably simple with v,cv,sf,mx,lm ignored.  Same calculation as 0x04?
	break;

  case 0x3C:	// UNSTABLE?
	break;
*/

  case 0x3D:
	ret = GPF(instr);
	break;

  case 0x3E:
	ret = GPL(instr);
	break;
	
  case 0x3F:
	ret = NCCT(instr);
	break;
 }

 if(FLAGS & 0x7f87e000)
  FLAGS |= 1 << 31;

 CR[31] = FLAGS;

 return(ret - 1);
}



// Each command with GTE_Instruction's work around it, for the recompiler, which knows the command
// when it compiles (no switch to go through each time).
#define GTE_COMMAND(name) static int32_t Command_##name(uint32_t instr)	\
{								\
 FLAGS = 0;							\
 int32_t ret = name(instr);						\
 if(FLAGS & 0x7f87e000)						\
  FLAGS |= 1 << 31;						\
 CR[31] = FLAGS;							\
 return(ret - 1);							\
}
GTE_COMMAND(RTPS)
GTE_COMMAND(NCLIP)
GTE_COMMAND(OP)
GTE_COMMAND(DPCS)
GTE_COMMAND(INTPL)
GTE_COMMAND(MVMVA)
GTE_COMMAND(NCDS)
GTE_COMMAND(CDP)
GTE_COMMAND(NCDT)
GTE_COMMAND(NCCS)
GTE_COMMAND(CC)
GTE_COMMAND(NCS)
GTE_COMMAND(NCT)
GTE_COMMAND(SQR)
GTE_COMMAND(DCPL)
GTE_COMMAND(DPCT)
GTE_COMMAND(AVSZ3)
GTE_COMMAND(AVSZ4)
GTE_COMMAND(RTPT)
GTE_COMMAND(GPF)
GTE_COMMAND(GPL)
GTE_COMMAND(NCCT)

static int32_t Command_None(uint32_t instr)
{
 (void)instr;
 FLAGS = 0;
 CR[31] = FLAGS;
 return(0);
}

GteCommand* GTE_CommandFunction(uint32_t instr)
{
 switch(instr & 0x3F)
 {
  case 0x00: case 0x01: return Command_RTPS;
  case 0x06: return Command_NCLIP;
  case 0x0C: return Command_OP;
  case 0x10: return Command_DPCS;
  case 0x11: return Command_INTPL;
  case 0x12: return Command_MVMVA;
  case 0x13: return Command_NCDS;
  case 0x14: return Command_CDP;
  case 0x16: return Command_NCDT;
  case 0x1B: return Command_NCCS;
  case 0x1C: return Command_CC;
  case 0x1E: return Command_NCS;
  case 0x20: return Command_NCT;
  case 0x28: return Command_SQR;
  case 0x1A: case 0x29: return Command_DCPL;
  case 0x2A: return Command_DPCT;
  case 0x2D: return Command_AVSZ3;
  case 0x2E: return Command_AVSZ4;
  case 0x30: return Command_RTPT;
  case 0x3D: return Command_GPF;
  case 0x3E: return Command_GPL;
  case 0x3F: return Command_NCCT;
  default: return Command_None;
 }
}

void gteState(struct SaveState* s)
{
 STATE(s, CR);
 STATE(s, FLAGS);
 STATE(s, Matrices);
 STATE(s, CRVectors);
 STATE(s, OFX);
 STATE(s, OFY);
 STATE(s, H);
 STATE(s, DQA);
 STATE(s, DQB);
 STATE(s, ZSF3);
 STATE(s, ZSF4);
 STATE(s, Vectors);
 STATE(s, RGB);
 STATE(s, OTZ);
 STATE(s, IR);
 STATE(s, XY_FIFO);
 STATE(s, Z_FIFO);
 STATE(s, RGB_FIFO);
 STATE(s, MAC);
 STATE(s, LZCS);
 STATE(s, LZCR);
 STATE(s, Reg23);
}
