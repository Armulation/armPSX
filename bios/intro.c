/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The intro, run where a shell would be (0x80030000, so an emulator's fast boot skips it): ARM and PSX
 * in Chakra Petch (SIL Open Font License 1.1) fading in on two blue triangles that slide together as a
 * cluster of voices slides into a wide C major chord, then "Open BIOS" coming in from left to right in
 * bands between two plucked notes, all dying away in the SPU's reverb. Its texture and waves come from
 * intro/make.py. */

#include "kernel.h"
#include "intro/data.h"

#define SPU16(a) REG16(0xbf801c00 + (a))

enum { FRAMES = 480, FADE_IN = 6, SHOWN = 180, REVEAL = 195, FADE_OUT = 390, HIDDEN = 438 };
// MAGPSX white, "Open BIOS" a blue grey (SUB_COLOUR times the texture's greys, 0x80 for 1: #b8b8c8), a
// band every BAND_FRAMES, each brightening over BAND_FADE.
enum { SUB_COLOUR = 0x685f5f, BAND = 6, BAND_FRAMES = 2, BAND_FADE = 8, GAP = 10 };
// ARM comes down and PSX up as they fade in, DRIFT pixels each, meeting as the chord arrives.
// Behind them, two flat 3-4-5 triangles (data.h's shapes), one the other turned half way round, tilted
// against the letters with their short sides on the diagonals: steel blues, a lighter one and a darker,
// added together where they overlap. They start both turned SHAPE_SWING degrees the same way, larger by
// GROW of 128 and MOVE out toward opposite corners, lit before the letters, and turn in together, one
// still the other turned half way round, their overlap a parallelogram that grows to as high as the
// letters as the chord arrives. It's brighter then by BLOOM of 128, settling over BLOOM_FRAMES.
enum { DRIFT = 36, GROW = 32, MOVE_X = 18, MOVE_Y = 22, BLOOM = 44, BLOOM_FRAMES = 24 };
enum { UPPER = 0x624636, LOWER = 0x50382c, BOTH = UPPER + LOWER };  // (0xBBGGRR: #364662, #2c3850)
// (the triangles reach 73 above and below the middle of the letters)
enum { TOP = 74, SUB_TOP = TOP + LOGO_H / 2 + 73 + 15 };
enum { WAVES_AT = 0x1000, REVERB_BASE = 0xe128, CLUT_Y = 256 };
// The sound: pitches and levels as base-2 logarithms in 1/256ths (data.h), so glides go evenly in pitch
// and swells and fades evenly in decibels. The chord comes in with the logo at -40 dB and swells
// quickly, then slowly to full, arriving as the logo does.
enum { VOICES = 14, CHORD = 12, ENTER = FADE_IN, ARRIVE = SHOWN, RELEASE = 372 };
enum { QUIET = -1701, FALL = 21, PLUCK_FALL = 26, SILENT = -2560 };  // (-40 dB; 30 and 37 dB a second; -60 dB)

struct Voice {
	uint8_t wave;
	int16_t to;  // (the chord's voices start from the cluster)
	uint16_t left, right;
};

// C major from C1 to C5 (C2 and C4 doubled a little apart), coming out of a cluster at 140-260 Hz.
static const struct Voice voices[CHORD] = {
	{ 0, NOTE_C1, 0x1800, 0x1800 },
	{ 1, NOTE_C2, 0x1380, 0x0e80 },
	{ 1, NOTE_C2_UP, 0x0e80, 0x1380 },
	{ 1, NOTE_G2, 0x0e80, 0x0e80 },
	{ 1, NOTE_C3, 0x0d00, 0x0d00 },
	{ 1, NOTE_E3, 0x0b80, 0x0b80 },
	{ 2, NOTE_G3, 0x0800, 0x0a00 },
	{ 2, NOTE_C4, 0x0800, 0x0600 },
	{ 2, NOTE_C4_UP, 0x0600, 0x0800 },
	{ 2, NOTE_E4, 0x0600, 0x0500 },
	{ 2, NOTE_G4, 0x0500, 0x0600 },
	{ 2, NOTE_C5, 0x0400, 0x0400 },
};
static const int16_t cluster[CHORD] = CLUSTER;

// The plucks as "Open BIOS" starts and ends: G4 and C5, each bending up a semitone into its note.
static const struct Pluck {
	int16_t from, to;
	uint16_t at, left, right;
} plucks[2] = {
	{ NOTE_F4S, NOTE_G4, REVEAL, 0x0c00, 0x0900 },
	{ NOTE_B4, NOTE_C5, REVEAL + 48, 0x0900, 0x0c00 },
};

// A hall of about 3 seconds: same- and cross-side loops of 130-150 ms, four comb taps, two all-passes.
static const uint16_t reverb[32] = {
	73, 51, 0x5999, 0x4000, 0xc800, 0x3333, 0xd333, 0x5c29, 0x4ccd, 0x4000,
	3305, 2470, 3110, 2270, 1438, 723, 2478, 1697, 1690, 970, 2989, 2159, 1315, 602, 981, 309,
	220, 300, 80, 140, 0x5000, 0x5000,
};

// A command's words, once the GPU is ready for a command.
static void gp0(const uint32_t* words, int n) {
	while (!(GPU_STATUS & 0x04000000)) {}
	for (int i = 0; i < n; i++) GPU_DATA = words[i];
}

static void vblank(void) {
	while (!(I_STAT & 1)) {}
	I_STAT = ~1u;
}

// RAM at 0x80100000 (cleared before the game starts) to the SPU's, by DMA.
static void spuUpload(uint32_t to, const void* from, uint32_t size) {
	void* buffer = (void*) 0x80100000;
	if (from) memcpy(buffer, from, size);
	else memset(buffer, 0, size);
	SPU16(0x1a6) = (uint16_t) (to >> 3);
	SPU16(0x1ac) = 4;
	SPU16(0x1aa) = 0xc020;
	for (int i = 0; i < 100000 && (SPU16(0x1ae) & 0x30) != 0x20; i++) {}
	uint32_t dpcr = DPCR;
	DPCR = dpcr | 0x00080000;
	REG32(0xbf8010c0) = 0x00100000;
	REG32(0xbf8010c4) = ((size + 63) / 64) << 16 | 0x10;
	REG32(0xbf8010c8) = 0x01000201;
	for (int i = 0; i < 1000000 && (REG32(0xbf8010c8) & 0x01000000); i++) {}
	DPCR = dpcr;
	SPU16(0x1aa) = 0xc000;
}

static void spuStart(void) {
	SPU16(0x180) = 0;
	SPU16(0x182) = 0;
	SPU16(0x18c) = 0xffff;
	SPU16(0x18e) = 0x00ff;
	SPU16(0x1aa) = 0xc000;
	spuUpload(REVERB_BASE << 3, NULL, 0x80000 - (REVERB_BASE << 3));
	spuUpload(WAVES_AT, introWaves, sizeof introWaves);
	for (int v = 0; v < 24; v++) {
		SPU16(v * 16) = 0;
		SPU16(v * 16 + 2) = 0;
	}
	for (int v = 0; v < VOICES; v++) {
		SPU16(v * 16 + 6) = (uint16_t) ((WAVES_AT + (v < CHORD ? voices[v].wave : 3) * 128) >> 3);
		SPU16(v * 16 + 8) = 0x000f;
		SPU16(v * 16 + 10) = 0x1fce;
	}
	for (int i = 0; i < 32; i++) SPU16(0x1c0 + i * 2) = reverb[i];
	SPU16(0x1a2) = REVERB_BASE;
	SPU16(0x198) = (1 << VOICES) - 1;
	SPU16(0x19a) = 0;
	SPU16(0x184) = 0x4800;
	SPU16(0x186) = 0x4800;
	SPU16(0x180) = 0x3fff;
	SPU16(0x182) = 0x3fff;
	SPU16(0x1aa) = 0xc080;
}

static void gpuStart(void) {
	uint32_t clut[8] = { 0 };
	for (int i = 1; i < 16; i++) {
		uint32_t g = (uint32_t) i * 31 / 15;
		clut[i / 2] |= (0x8000 | g | g << 5 | g << 10) << (i & 1) * 16;
	}
	GPU_STATUS = 0x00000000;
	GPU_STATUS = 0x03000001;
	GPU_STATUS = REG8(0xbfc7ff50)=='E' ? 0x08000009 : 0x08000001;
	GPU_STATUS = 0x05000000;
	GPU_STATUS = 0x06c60260;
	GPU_STATUS = REG8(0xbfc7ff50)=='E' ? 0x07045024 : 0x07040010;
	static const uint32_t setup[6] = { 0xe100042a, 0xe2000000, 0xe3000000, 0xe403bd3f, 0xe5000000, 0xe6000000 };
	for (int i = 0; i < 6; i++) gp0(&setup[i], 1);
	gpuDw(640, 0, LOGO_W / 4, TEXTURE_H, (const uint32_t*) logoTexture);
	gpuDw(640, CLUT_Y, 16, 1, clut);
}

// Part of the texture (from u, v) at x, y, its greys times a colour (0xBBGGRR, 0x80 for 1), opaque or
// blended (command 0x66) as the last blend() set.
static void sprite(uint32_t command, uint32_t colour, int x, int y, int u, int v, int w, int h) {
	const uint32_t words[4] = { command << 24 | colour, (uint32_t) (y << 16 | (x & 0xffff)),
	                            (uint32_t) (CLUT_Y << 6 | 640 / 16) << 16 | (uint32_t) (v << 8 | u), (uint32_t) (h << 16 | w) };
	gp0(words, 4);
}

// What's drawn blended from now on is added to the picture (mode 1) or taken from it (2).
static void blend(uint32_t mode) {
	const uint32_t word = 0xe100040a | mode << 5;
	gp0(&word, 1);
}

// A colour (0xBBGGRR) times level / 128.
static uint32_t dim(uint32_t c, uint32_t level) {
	uint32_t r = (c & 0xff) * level >> 7, g = (c >> 8 & 0xff) * level >> 7, b = (c >> 16 & 0xff) * level >> 7;
	return (r > 255 ? 255 : r) | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b) << 16;
}

// A flat triangle, blended.
static void triangle(uint32_t colour, const int xy[6]) {
	uint32_t words[4] = { 0x22000000 | colour };
	for (int i = 0; i < 3; i++) words[1 + i] = (uint32_t) (xy[i * 2 + 1] << 16 | (xy[i * 2] & 0xffff));
	gp0(words, 4);
}

// A shape's n corners k of 128 of the way out: turned about the middle of the letters, grown and moved
// (sign: toward which corner).
static void placed(const int16_t shape[][2], int n, int sign, int k, int* xy) {
	int cosine = shapeTurn[k][0], sine = -shapeTurn[k][1], grow = 128 + GROW * k / 128;
	for (int i = 0; i < n; i++) {
		int x = shape[i][0], y = shape[i][1];
		int tx = ((x * cosine - y * sine) >> 14) * grow >> 7, ty = ((x * sine + y * cosine) >> 14) * grow >> 7;
		xy[i * 2] = 160 + ((tx + 8) >> 4) + sign * MOVE_X * k / 128;
		xy[i * 2 + 1] = TOP + LOGO_H / 2 + ((ty + 8) >> 4) + sign * MOVE_Y * k / 128;
	}
}

// t of n (0 to n) eased in and out (quadratic), 0 to 128.
static uint32_t ease(int t, int n) {
	uint32_t x = (uint32_t) t * 128 / (uint32_t) n;
	return x < 64 ? x * x / 64 : 128 - (128 - x) * (128 - x) / 64;
}

// t of n eased out (quadratic), 0 to 128.
static uint32_t easeOut(int t, int n) {
	uint32_t x = (uint32_t) t * 128 / (uint32_t) n;
	return 128 - (128 - x) * (128 - x) / 128;
}

static uint32_t textLevel(int f) {
	if (f < FADE_IN || f >= HIDDEN) return 0;
	if (f < SHOWN) return ease(f - FADE_IN, SHOWN - FADE_IN);
	if (f < FADE_OUT) return 128;
	return ease(HIDDEN - f, HIDDEN - FADE_OUT);
}

static void draw(int f) {
	const uint32_t clear[3] = { 0x02000000, 0, 240 << 16 | 320 };
	gp0(clear, 3);
	if (f < FADE_IN || f >= HIDDEN) return;
	uint32_t level = textLevel(f), blue = level, bloom = 0;
	int out = 0, half = (SHOWN - FADE_IN) / 2, since = f - SHOWN;
	if (f < SHOWN) {
		out = 128 - (int) level;
		blue = f - FADE_IN < half ? ease(f - FADE_IN, half) : 128;
	}
	int xy[8], drift = DRIFT * out / 128;
	blend(1);
	placed(shapeA, 3, -1, out, xy);
	triangle(dim(UPPER, blue), xy);
	placed(shapeB, 3, 1, out, xy);
	triangle(dim(LOWER, blue), xy);
	if (since >= 0 && since < BLOOM_FRAMES) {
		bloom = BLOOM * (uint32_t) ((BLOOM_FRAMES - since) * (BLOOM_FRAMES - since)) / (BLOOM_FRAMES * BLOOM_FRAMES);
		placed(shapeBand, 4, 1, 0, xy);
		triangle(dim(BOTH, bloom), xy);
		triangle(dim(BOTH, bloom), xy + 2);
	}
	// The letters: the picture under them taken away by as much as each texel covers and they've faded
	// in (exactly so on the overlap, where they end up), then their grey added, so their soft edges and
	// their fade mix with the blue
	int left = (320 - LOGO_INK) / 2;
	for (int pass = 0; pass < 2; pass++) {
		// (a texel's 31 of 31 times 0x84 comes to 1)
		uint32_t colour = pass ? level * 0x010101 : dim(dim(BOTH, (blue + bloom) * 0x84 >> 8), level);
		blend(pass ? 1 : 2);
		sprite(0x66, colour, left, TOP - drift, 0, 0, LOGO_SPLIT, LOGO_H);
		sprite(0x66, colour, left + LOGO_SPLIT, TOP + drift, LOGO_SPLIT, 0, LOGO_W - LOGO_SPLIT, LOGO_H);
	}
	for (int b = 0; b * BAND < SUB_W; b++) {
		int t = f - REVEAL - b * BAND_FRAMES;
		if (t <= 0) break;
		uint32_t band = t >= BAND_FADE ? 128 : ease(t, BAND_FADE);
		int w = SUB_W - b * BAND < BAND ? SUB_W - b * BAND : BAND;
		sprite(0x64, dim(SUB_COLOUR, band * level >> 7), (320 - SUB_W) / 2 + b * BAND, SUB_TOP, b * BAND, SUB_Y, w, SUB_H);
	}
}

// 2^(x/256): times 4096 for a level (x at most 0), as a pitch register value for a pitch (x above 0).
static uint32_t exp2(int x) {
	uint32_t v = exp2Table[x & 255];
	return x <= 0 ? v >> (-(x >> 8)) : v << (x >> 8) >> 12;
}

static void voice(int v, int pitch, int level, uint16_t left, uint16_t right) {
	uint32_t a = level <= SILENT ? 0 : exp2(level);
	SPU16(v * 16) = (uint16_t) (left * a >> 12);
	SPU16(v * 16 + 2) = (uint16_t) (right * a >> 12);
	SPU16(v * 16 + 4) = (uint16_t) exp2(pitch);
}

void intro(void) {
	int level[VOICES];
	gpuStart();
	spuStart();
	for (int f = 0; f < FRAMES; f++) {
		vblank();
		draw(f);
		if (f == 1) GPU_STATUS = 0x03000000;
		uint16_t keyOn = 0;
		// The chord: each voice's glide starts at its own time and all of them arrive together.
		for (int v = 0; v < CHORD && f >= ENTER; v++) {
			const struct Voice* n = &voices[v];
			int glideAt = 20 + v * 7 % 24, pitch = cluster[v];
			if (f == ENTER) keyOn |= 1 << v;
			if (f >= ARRIVE) pitch = n->to;
			else if (f > glideAt) pitch += (n->to - pitch) * (int) ease(f - glideAt, ARRIVE - glideAt) / 128;
			if (f < ARRIVE) level[v] = QUIET - QUIET * (int) easeOut(f - ENTER, ARRIVE - ENTER) / 128;
			else if (f < RELEASE) level[v] = 0;
			else level[v] -= FALL;
			voice(v, pitch, level[v], n->left, n->right);
		}
		for (int k = 0; k < 2; k++) {
			const struct Pluck* n = &plucks[k];
			int v = CHORD + k, a = f - n->at;
			if (a < 0) continue;
			if (!a) keyOn |= 1 << v;
			level[v] = a ? level[v] - PLUCK_FALL : 0;
			voice(v, n->from + (n->to - n->from) * (int) ease(a < 8 ? a : 8, 8) / 128, level[v], n->left, n->right);
		}
		if (keyOn) SPU16(0x188) = keyOn;
	}
	SPU16(0x18c) = (1 << VOICES) - 1;
	SPU16(0x180) = 0;
	SPU16(0x182) = 0;
	SPU16(0x1aa) = 0xc000;
}
