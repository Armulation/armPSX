/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The GL renderer: the GPU's drawing done with OpenGL ES 3.0 into a VRAM image scale times VRAM's
 * size, for the picture. VRAM for the emulation (reads, the CPU's view) stays the software
 * renderer's, so the emulation runs the same with either. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct Gles;
struct Glr;

// On gl's context, current while the renderer is used. NULL, with why in error, on failure.
struct Glr* glrCreate(struct Gles* gl, int scale, char* error, size_t errorSize);
void glrDestroy(struct Glr*);

// What the primitives are drawn with: the GPU's settings when each is drawn.
struct GlrState {
	int32_t clipX0, clipY0, clipX1, clipY1;
	uint32_t texPageX, texPageY, texMode;  // texMode 0-2 (4-bit, 8-bit, 15-bit)
	uint32_t tww, twh, twx, twy;
	bool maskSet, maskEval, dither;
	int blend;  // -1 opaque, 0-3 semi-transparent
	uint32_t clut;  // the command's CLUT field
	int skip;  // lines not drawn (480i, the field shown): -1 none, 0 even, 1 odd
};

// An interpolated value (texture u, v; red, green, blue) as the GPU steps it: at VRAM pixel (x, y) it
// is base + dx * x + dy * y (modulo 2^32), the value in the top 8 bits.
struct GlrPlane {
	uint32_t base, dx, dy;
};

struct GlrVertex {
	int32_t x, y;
	uint32_t r, g, b;
};

// PGXP's vertices: sub-pixel positions, texture coordinates and colors (0-255), with w for perspective
// (1: affine).
struct GlrPrecise {
	float x[3], y[3], w[3], u[3], v[3], rgb[3][3];
	bool perspective;  // drawn in perspective by w
	bool depth;  // w gives its depth (the PGXP depth buffer)
};

// planes: u, v, red, green, blue; uvRect: the texture coordinates' bounds (u, v, then u, v). With
// precise, the triangle is drawn at its vertices and its texture coordinates and colors interpolated
// from them.
void glrTriangle(struct Glr*, const struct GlrState*, const int32_t xy[3][2], const struct GlrPlane planes[5], const int32_t uvRect[4],
                 bool textured, bool raw, bool dither, const struct GlrPrecise* precise);
void glrSprite(struct Glr*, const struct GlrState*, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t u, uint32_t v,
               uint32_t color, bool flipX, bool flipY, bool textured, bool raw);
void glrLine(struct Glr*, const struct GlrState*, const struct GlrVertex v[2], bool dither);
void glrFill(struct Glr*, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, int skip);
void glrCopy(struct Glr*, int32_t sx, int32_t sy, int32_t dx, int32_t dy, int32_t w, int32_t h, bool maskSet, bool maskEval);
// A rectangle of VRAM words (vram is 1024 wide) the CPU wrote; it may wrap around VRAM's edges.
void glrUpload(struct Glr*, const uint16_t* vram, int32_t x, int32_t y, int32_t w, int32_t h);
// The same for a CPU transfer that ended: with texture replacement, a replacement for its words is
// drawn over it, and with dumping, they're dumped.
void glrUploaded(struct Glr*, const uint16_t* vram, int32_t x, int32_t y, int32_t w, int32_t h);
// The texture replacement and dump folders (NULL: none; the renderer keeps it).
struct Texrep;
void glrTexrep(struct Glr*, struct Texrep* t);

// Draws everything and makes the picture: VRAM's displayed area (width by height VRAM pixels from
// x, y; for 24-bit, width is in picture pixels), or black with the display off.
void glrPicture(struct Glr*, int32_t x, int32_t y, int32_t width, int32_t height, bool mode24, bool off);
// A crosshair on the picture, centred at x, y (0-1 across and down), in color (0xRRGGBB).
void glrCrosshair(struct Glr*, float x, float y, uint32_t color);
// The picture: its GL framebuffer and size, or its pixels (0xRRGGBB, top row first).
unsigned glrPictureFramebuffer(struct Glr*, int* width, int* height);
void glrReadPicture(struct Glr*, uint32_t* pixels);
// The picture copied to framebuffer (a frontend's): bottom row first, or with flip false top row first.
void glrShow(struct Glr*, unsigned framebuffer, bool flip);
// For a context sharing objects with the renderer's: the picture's texture, and a sync that context
// waits for before reading it. glrWaitShared has the renderer wait for that context's sync before
// drawing on.
unsigned glrPictureShared(struct Glr*, void** sync);
// With later set, glrPicture leaves the picture to be made where it's shown: glrPictureInto draws it
// (upside down, as the frontend has it) into a texture of a context sharing the renderer's, and
// returns the sync that context waits for. Anything else reading the picture makes it first.
void glrPictureLater(struct Glr*, bool later);
void* glrPictureInto(struct Glr*, unsigned texture);
void glrWaitShared(struct Glr*, void* sync);
// Counts of what the renderer asked of GL (for tests).
enum { GLR_FRAMES, GLR_FLUSHES, GLR_DRAWS, GLR_VERTICES, GLR_SYNCS, GLR_FILLS, GLR_COPIES, GLR_UPLOADS, GLR_STATS };
void glrStats(struct Glr*, uint64_t stats[GLR_STATS]);
// How it draws: GLR_* together (0: as the GPU does).
enum { GLR_BILINEAR = 1, GLR_SCALED_DITHER = 2, GLR_NO_DITHER = 4, GLR_TRUE_COLOR = 8, GLR_CHROMA = 16, GLR_DOWNSAMPLE = 32, GLR_JINC2 = 64, GLR_XBR = 128, GLR_DEPTH = 256,
       GLR_MSAA_SHIFT = 9, GLR_MSAA_MASK = 3 << 9, GLR_HIGH_TEXTURES = 2048, GLR_FAST = 4096 };  // MSAA: 2, 4 or 8 samples (1-3 << GLR_MSAA_SHIFT); GLR_HIGH_TEXTURES: 16-bit textures read at scale (replaced ones' detail); GLR_FAST: colours and texture coordinates as the GPU interpolates them, not as the console steps them
void glrOptions(struct Glr*, int options);
// Where primitives are listed as they come (for tests), or NULL.
extern FILE* glrLogFile;
// VRAM as drawn, at 1x (for tests).
void glrReadVram(struct Glr*, uint16_t* vram);
