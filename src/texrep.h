/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TEXREP_H
#define TEXREP_H

#include <stdbool.h>
#include <stdint.h>

// Texture replacement: pictures the CPU writes into VRAM, found by their words' hash in a folder of
// PNGs named WxH-hash.png (any size, drawn over the written rectangle), or dumped there.
struct Texrep;

// A replacement folder (NULL: none) and a dump folder (NULL: none); NULL when neither. Preloaded,
// every replacement is read now rather than when first used.
struct Texrep* texrepCreate(const char* replaceDir, const char* dumpDir, bool preload);
void texrepDestroy(struct Texrep* t);
// The hash of a rectangle of VRAM words (vram is 1024 wide, the rectangle inside it).
uint64_t texrepHash(const uint16_t* vram, int x, int y, int w, int h);
// Whether the folder has a replacement for it.
bool texrepHas(struct Texrep* t, int w, int h, uint64_t hash);
// Its pixels (RGBA, 8 bits each, malloc'ed) and size; NULL when it can't be read.
uint8_t* texrepLoad(struct Texrep* t, int w, int h, uint64_t hash, int* width, int* height);
// The rectangle saved to the dump folder as a PNG, once per hash.
void texrepDump(struct Texrep* t, const uint16_t* vram, int x, int y, int w, int h, uint64_t hash);

#endif
