/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ZIPDISC_H
#define ZIPDISC_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

// A zipped disc: its files unpacked into a folder of their own (made for it, removed with
// zipRemove), and the disc image among them to open (an .m3u's first, then a .cue, .ccd, .mds,
// .chd, .pbp or .ecm). The files' size unpacked, for seeing whether they fit somewhere first.
bool zipSize(const char* zip, uint64_t* size);
bool zipUnpack(const char* zip, const char* folder, char* image, size_t imageSize, char* error, size_t errorSize);
void zipRemove(const char* folder);
// The folders zipUnpack made in base for processes no longer running (left by a crash) removed.
void zipRemoveStale(const char* base);
// Memory the system can still give (bytes; 0 when it can't be told).
uint64_t zipMemoryAvailable(void);

#endif
