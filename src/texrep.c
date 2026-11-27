/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "texrep.h"

#include <dirent.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <miniz.h>

// Hashes kept in open-addressed sets (0 is empty; a hash of 0 is kept as 1)
struct Set {
	uint64_t* keys;
	size_t count, size;
};

struct Preloaded {
	uint64_t key;
	int width, height;
	uint8_t* pixels;
};

struct Texrep {
	char replaceDir[1024], dumpDir[1024];
	struct Set have, dumped;
	struct Preloaded* preloaded;
	size_t preloadedCount;
};

static uint64_t key(int w, int h, uint64_t hash) {
	uint64_t k = hash ^ ((uint64_t) w << 48) ^ ((uint64_t) h << 32);
	return k ? k : 1;
}

static bool setHas(const struct Set* s, uint64_t k) {
	if (!s->size) return false;
	for (size_t i = k & (s->size - 1);; i = (i + 1) & (s->size - 1)) {
		if (s->keys[i] == k) return true;
		if (!s->keys[i]) return false;
	}
}

static void setAdd(struct Set* s, uint64_t k) {
	if ((s->count + 1) * 2 > s->size) {
		struct Set n = { NULL, 0, s->size ? s->size * 2 : 256 };
		n.keys = calloc(n.size, sizeof *n.keys);
		if (!n.keys) return;
		for (size_t i = 0; i < s->size; i++) {
			if (s->keys[i]) setAdd(&n, s->keys[i]);
		}
		free(s->keys);
		*s = n;
	}
	size_t i = k & (s->size - 1);
	while (s->keys[i] && s->keys[i] != k) i = (i + 1) & (s->size - 1);
	if (!s->keys[i]) s->count++;
	s->keys[i] = k;
}

static bool nameOf(const char* name, int* w, int* h, uint64_t* hash) {
	char rest[8];
	return sscanf(name, "%dx%d-%16" SCNx64 "%7s", w, h, hash, rest) == 4 && !strcmp(rest, ".png");
}

static void scan(const char* dir, struct Set* s) {
	DIR* d = opendir(dir);
	if (!d) return;
	struct dirent* e;
	while ((e = readdir(d))) {
		int w, h;
		uint64_t hash;
		if (nameOf(e->d_name, &w, &h, &hash)) setAdd(s, key(w, h, hash));
	}
	closedir(d);
}

static uint8_t* pngRead(const char* path, int* width, int* height);

// Every replacement in the folder read into memory.
static void preload(struct Texrep* t) {
	DIR* d = opendir(t->replaceDir);
	if (!d) return;
	struct dirent* e;
	while ((e = readdir(d))) {
		int w, h;
		uint64_t hash;
		if (!nameOf(e->d_name, &w, &h, &hash)) continue;
		char path[1400];
		snprintf(path, sizeof path, "%s/%s", t->replaceDir, e->d_name);
		struct Preloaded p = { key(w, h, hash), 0, 0, NULL };
		p.pixels = pngRead(path, &p.width, &p.height);
		struct Preloaded* more = p.pixels ? realloc(t->preloaded, (t->preloadedCount + 1) * sizeof *more) : NULL;
		if (!more) {
			free(p.pixels);
			continue;
		}
		t->preloaded = more;
		t->preloaded[t->preloadedCount++] = p;
	}
	closedir(d);
}

struct Texrep* texrepCreate(const char* replaceDir, const char* dumpDir, bool preloadAll) {
	if (!replaceDir && !dumpDir) return NULL;
	struct Texrep* t = calloc(1, sizeof *t);
	if (!t) return NULL;
	if (replaceDir) {
		snprintf(t->replaceDir, sizeof t->replaceDir, "%s", replaceDir);
		scan(replaceDir, &t->have);
		if (preloadAll) preload(t);
	}
	if (dumpDir) {
		snprintf(t->dumpDir, sizeof t->dumpDir, "%s", dumpDir);
		// (the folder and its parents made as needed)
		char path[1024];
		snprintf(path, sizeof path, "%s", dumpDir);
		for (char* p = path + 1; *p; p++) {
			if (*p != '/') continue;
			*p = 0;
			mkdir(path, 0755);
			*p = '/';
		}
		mkdir(path, 0755);
		scan(dumpDir, &t->dumped);
	}
	return t;
}

void texrepDestroy(struct Texrep* t) {
	if (!t) return;
	for (size_t i = 0; i < t->preloadedCount; i++) free(t->preloaded[i].pixels);
	free(t->preloaded);
	free(t->have.keys);
	free(t->dumped.keys);
	free(t);
}

uint64_t texrepHash(const uint16_t* vram, int x, int y, int w, int h) {
	uint64_t hash = 0xCBF29CE484222325ull;
	for (int j = 0; j < h; j++) {
		const uint16_t* row = &vram[((y + j) & 511) * 1024];
		for (int i = 0; i < w; i++) {
			hash = (hash ^ row[(x + i) & 1023]) * 0x100000001B3ull;
		}
	}
	return hash;
}

bool texrepHas(struct Texrep* t, int w, int h, uint64_t hash) {
	return t && setHas(&t->have, key(w, h, hash));
}

static uint32_t be32(const uint8_t* p) {
	return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 8 | p[3];
}

static int paeth(int a, int b, int c) {
	int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
	return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

// A PNG's pixels as RGBA: 8-bit grey, grey and alpha, RGB, RGBA or palette, not interlaced.
static uint8_t* pngRead(const char* path, int* width, int* height) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t* file = size > 8 ? malloc((size_t) size) : NULL;
	bool read = file && fread(file, 1, (size_t) size, f) == (size_t) size;
	fclose(f);
	if (!read || memcmp(file, "\x89PNG\r\n\x1A\n", 8)) {
		free(file);
		return NULL;
	}
	uint32_t w = 0, h = 0;
	int depth = 0, type = -1, interlace = 0;
	uint8_t palette[256][4];
	memset(palette, 255, sizeof palette);
	uint8_t* data = NULL;
	size_t dataSize = 0;
	for (long at = 8; at + 12 <= size;) {
		uint32_t len = be32(file + at);
		const uint8_t* kind = file + at + 4;
		const uint8_t* body = file + at + 8;
		if (at + 12 + (long) len > size) break;
		if (!memcmp(kind, "IHDR", 4) && len >= 13) {
			w = be32(body);
			h = be32(body + 4);
			depth = body[8];
			type = body[9];
			interlace = body[12];
		} else if (!memcmp(kind, "PLTE", 4)) {
			for (uint32_t i = 0; i < len / 3 && i < 256; i++) memcpy(palette[i], body + i * 3, 3);
		} else if (!memcmp(kind, "tRNS", 4) && type == 3) {
			for (uint32_t i = 0; i < len && i < 256; i++) palette[i][3] = body[i];
		} else if (!memcmp(kind, "IDAT", 4)) {
			uint8_t* more = realloc(data, dataSize + len);
			if (!more) break;
			data = more;
			memcpy(data + dataSize, body, len);
			dataSize += len;
		} else if (!memcmp(kind, "IEND", 4)) {
			break;
		}
		at += 12 + (long) len;
	}
	free(file);
	int channels = type == 0 ? 1 : type == 2 ? 3 : type == 3 ? 1 : type == 4 ? 2 : type == 6 ? 4 : 0;
	if (!data || !channels || depth != 8 || interlace || !w || !h || w > 8192 || h > 8192) {
		free(data);
		return NULL;
	}
	size_t stride = (size_t) w * (size_t) channels, rawSize = (stride + 1) * h;
	uint8_t* raw = malloc(rawSize);
	uint8_t* out = malloc((size_t) w * h * 4);
	bool ok = raw && out && tinfl_decompress_mem_to_mem(raw, rawSize, data, dataSize, TINFL_FLAG_PARSE_ZLIB_HEADER) == rawSize;
	free(data);
	// Each row unfiltered against the one above
	for (uint32_t y = 0; ok && y < h; y++) {
		uint8_t* row = raw + y * (stride + 1) + 1;
		const uint8_t* up = y ? row - (stride + 1) : NULL;
		int filter = row[-1];
		for (size_t i = 0; i < stride; i++) {
			int a = i >= (size_t) channels ? row[i - channels] : 0, b = up ? up[i] : 0, c = up && i >= (size_t) channels ? up[i - channels] : 0;
			switch (filter) {
			case 1: row[i] = (uint8_t) (row[i] + a); break;
			case 2: row[i] = (uint8_t) (row[i] + b); break;
			case 3: row[i] = (uint8_t) (row[i] + (a + b) / 2); break;
			case 4: row[i] = (uint8_t) (row[i] + paeth(a, b, c)); break;
			case 0: break;
			default: ok = false;
			}
		}
		for (uint32_t x = 0; x < w; x++) {
			const uint8_t* s = row + x * (size_t) channels;
			uint8_t* d = out + ((size_t) y * w + x) * 4;
			if (type == 3) memcpy(d, palette[s[0]], 4);
			else if (channels <= 2) d[0] = d[1] = d[2] = s[0], d[3] = channels == 2 ? s[1] : 255;
			else d[0] = s[0], d[1] = s[1], d[2] = s[2], d[3] = channels == 4 ? s[3] : 255;
		}
	}
	free(raw);
	if (!ok) {
		free(out);
		return NULL;
	}
	*width = (int) w;
	*height = (int) h;
	return out;
}

uint8_t* texrepLoad(struct Texrep* t, int w, int h, uint64_t hash, int* width, int* height) {
	if (!texrepHas(t, w, h, hash)) return NULL;
	for (size_t i = 0; i < t->preloadedCount; i++) {
		const struct Preloaded* p = &t->preloaded[i];
		if (p->key != key(w, h, hash)) continue;
		uint8_t* copy = malloc((size_t) p->width * p->height * 4);
		if (copy) memcpy(copy, p->pixels, (size_t) p->width * p->height * 4);
		*width = p->width;
		*height = p->height;
		return copy;
	}
	char path[1200];
	snprintf(path, sizeof path, "%s/%dx%d-%016" PRIx64 ".png", t->replaceDir, w, h, hash);
	return pngRead(path, width, height);
}

void texrepDump(struct Texrep* t, const uint16_t* vram, int x, int y, int w, int h, uint64_t hash) {
	if (!t || !t->dumpDir[0] || setHas(&t->dumped, key(w, h, hash))) return;
	setAdd(&t->dumped, key(w, h, hash));
	uint8_t* rgba = malloc((size_t) w * h * 4);
	if (!rgba) return;
	// Each word's colour at 8 bits; a word of 0 (drawn as nothing) transparent
	for (int j = 0; j < h; j++) {
		for (int i = 0; i < w; i++) {
			uint16_t v = vram[((y + j) & 511) * 1024 + ((x + i) & 1023)];
			uint8_t* d = rgba + ((size_t) j * w + i) * 4;
			for (int k = 0; k < 3; k++) {
				int c = v >> (5 * k) & 31;
				d[k] = (uint8_t) (c << 3 | c >> 2);
			}
			d[3] = v ? 255 : 0;
		}
	}
	size_t size = 0;
	void* png = tdefl_write_image_to_png_file_in_memory_ex(rgba, w, h, 4, &size, 6, MZ_FALSE);
	free(rgba);
	if (!png) return;
	char path[1200];
	snprintf(path, sizeof path, "%s/%dx%d-%016" PRIx64 ".png", t->dumpDir, w, h, hash);
	FILE* f = fopen(path, "wb");
	if (f) {
		fwrite(png, 1, size, f);
		fclose(f);
	}
	mz_free(png);
}
