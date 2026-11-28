/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ZIPDISC_H
#define ZIPDISC_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

// A zipped disc: its files unpacked into a folder of their own (made for it, removed with
// zipRemove), and the disc image among them to open (an .m3u's first, then a .cue, .ccd, .mds,
// .chd, .pbp or .ecm). The files' size unpacked, for seeing whether they fit somewhere first.
bool zipSize(const char* zip, uint64_t* size);
bool zipUnpack(const char* zip, const char* folder, char* image, size_t imageSize, char* error, size_t errorSize);
void zipRemove(const char* folder);
// The folders zipUnpack made in base for processes no longer running (left by a crash) removed.
void zipRemoveStale(const char* base);
// Or into RAM as it unpacks, each file in blocks compressed with LZ4 (memory only, under a folder of
// its own name that zipOpen knows), stopping when the blocks reach limit bytes. A zip holding a
// .chd can't be (it's compressed already): false with error empty.
bool zipUnpackCompressed(const char* zip, uint64_t limit, char* image, size_t imageSize, char* error, size_t errorSize, uint64_t* used);
// A file of the unpacked disc in RAM read as a FILE* (NULL for any other path); and the memory freed.
FILE* zipOpen(const char* path, const char* mode);
void zipFreeCompressed(void);
// Memory the system can still give (bytes; 0 when it can't be told).
uint64_t zipMemoryAvailable(void);

#endif
