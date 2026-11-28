/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The kanji font in ROM (font/: Shinonome 14-dot, public domain, as PCSX-Redux's OpenBIOS packs it):
 * a Shift-JIS character's 16x15 glyph (30 bytes). The font sits where the retail one does, 0xbfc66000
 * and 0x3d68 bytes on; its characters' order (this table) comes from PCSX-Redux's OpenBIOS:
 *
 * MIT License, Copyright (c) 2019 PCSX-Redux authors. Permission is hereby granted, free of charge, to
 * any person obtaining a copy of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the rights to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the following conditions: The above
 * copyright notice and this permission notice shall be included in all copies or substantial portions
 * of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#include "kernel.h"

static const struct {
	uint16_t codepoint, offset;
} order[] = {
	{0x8140, 0x0000}, {0x8180, 0x003f}, {0x81ad, 0x006d}, {0x81b8, 0x006c}, {0x81c0, 0x0080}, {0x81c8, 0x0074},
	{0x81cf, 0x008f}, {0x81da, 0x007b}, {0x81e9, 0x00a9}, {0x81f0, 0x008a}, {0x81f8, 0x00b8}, {0x81fc, 0x0092},
	{0x81fd, 0x00bd}, {0x824f, 0x0093}, {0x8259, 0x0119}, {0x8260, 0x009d}, {0x827a, 0x013a}, {0x8281, 0x00b7},
	{0x829b, 0x015b}, {0x829f, 0x00d1}, {0x82f2, 0x01b2}, {0x8340, 0x0124}, {0x837f, 0x023f}, {0x8380, 0x0163},
	{0x8397, 0x0257}, {0x839f, 0x017a}, {0x83b7, 0x0277}, {0x83bf, 0x0192}, {0x83d7, 0x0297}, {0x8440, 0x01aa},
	{0x8461, 0x0321}, {0x8470, 0x01cb}, {0x847f, 0x033f}, {0x8480, 0x01da}, {0x8492, 0x0352}, {0x849f, 0x01ec},
	{0x889f, 0x0000}, {0x8900, 0x001e}, {0x897f, 0x009c}, {0x8a00, 0x00da}, {0x8a7f, 0x0158}, {0x8b00, 0x0196},
	{0x8b7f, 0x0214}, {0x8c00, 0x0252}, {0x8c7f, 0x02d0}, {0x8d00, 0x030e}, {0x8d7f, 0x038c}, {0x8e00, 0x03ca},
	{0x8e7f, 0x0448}, {0x8f00, 0x0486}, {0x8f7f, 0x0504}, {0x9000, 0x0542}, {0x907f, 0x05c0}, {0x9100, 0x05fe},
	{0x917f, 0x067c}, {0x9200, 0x06ba}, {0x927f, 0x0738}, {0x9300, 0x0776}, {0x937f, 0x07f4}, {0x9400, 0x0832},
	{0x947f, 0x08b0}, {0x9500, 0x08ee}, {0x957f, 0x096c}, {0x9600, 0x09aa}, {0x967f, 0x0a28}, {0x9700, 0x0a66},
	{0x977f, 0x0ae4}, {0x9800, 0x0b22}, {0xffff, 0x0000},
};

uint32_t kanjiOffset(uint32_t c) {
	c &= 0xffff;
	int i = 0;
	// (the font's second part starts the table again, at 0x889f)
	for (i = c >= 0x889f ? 36 : 0; order[i + 1].codepoint != 0xffff && order[i + 1].codepoint <= c; i++) {}
	return c - order[i].codepoint + order[i].offset;
}

uint32_t kanjiAddress(uint32_t c) {
	c &= 0xffff;
	uint32_t base;
	if (c >= 0x8140 && c <= 0x84be) base = 0xbfc66000;
	else if (c >= 0x889f && c <= 0x9872) base = 0xbfc66000 + 0x3d68;
	else return 0xffffffff;
	return base + kanjiOffset(c) * 0x1e;
}
