/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "zipdisc.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <miniz.h>
#include "lz4.h"

static size_t readAt(void* opaque, mz_uint64 offset, void* buf, size_t n) {
	FILE* f = opaque;
	if (fseeko(f, (off_t) offset, SEEK_SET)) return 0;
	return fread(buf, 1, n, f);
}

static size_t writeOut(void* opaque, mz_uint64 offset, const void* buf, size_t n) {
	(void) offset;
	return fwrite(buf, 1, n, (FILE*) opaque);
}

static bool open(mz_zip_archive* z, FILE** f, const char* zip) {
	memset(z, 0, sizeof *z);
	*f = fopen(zip, "rb");
	if (!*f) return false;
	fseeko(*f, 0, SEEK_END);
	off_t size = ftello(*f);
	z->m_pRead = readAt;
	z->m_pIO_opaque = *f;
	if (size > 0 && mz_zip_reader_init(z, (mz_uint64) size, 0)) return true;
	fclose(*f);
	return false;
}

bool zipSize(const char* zip, uint64_t* size) {
	mz_zip_archive z;
	FILE* f;
	if (!open(&z, &f, zip)) return false;
	*size = 0;
	for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z); i++) {
		mz_zip_archive_file_stat st;
		if (mz_zip_reader_file_stat(&z, i, &st)) *size += st.m_uncomp_size;
	}
	mz_zip_reader_end(&z);
	fclose(f);
	return true;
}

static bool hasExtension(const char* name, const char* ext) {
	size_t n = strlen(name), e = strlen(ext);
	return n > e && !strcasecmp(name + n - e, ext);
}

// Its folders made, from the one the files go into on
static void makeFolders(const char* path, size_t from) {
	char p[4096];
	snprintf(p, sizeof p, "%s", path);
	for (char* c = p + from; *c; c++) {
		if (*c != '/') continue;
		*c = 0;
		mkdir(p, 0755);
		*c = '/';
	}
}

bool zipUnpack(const char* zip, const char* folder, char* image, size_t imageSize, char* error, size_t errorSize) {
	static const char* const kinds[] = { ".m3u", ".cue", ".ccd", ".mds", ".chd", ".pbp", ".ecm" };
	mz_zip_archive z;
	FILE* f;
	if (!open(&z, &f, zip)) {
		snprintf(error, errorSize, "can't read the zip");
		return false;
	}
	mkdir(folder, 0700);
	int best = (int) (sizeof kinds / sizeof *kinds);
	image[0] = 0;
	bool ok = true;
	for (mz_uint i = 0; ok && i < mz_zip_reader_get_num_files(&z); i++) {
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
		// (no way out of the folder)
		if (st.m_filename[0] == '/' || strstr(st.m_filename, "..")) continue;
		char path[4096];
		snprintf(path, sizeof path, "%s/%s", folder, st.m_filename);
		makeFolders(path, strlen(folder) + 1);
		FILE* out = fopen(path, "wb");
		ok = out && mz_zip_reader_extract_to_callback(&z, i, writeOut, out, 0);
		if (out && fclose(out)) ok = false;
		if (!ok) {
			snprintf(error, errorSize, "can't unpack %s (%s)", st.m_filename, out ? mz_zip_get_error_string(mz_zip_get_last_error(&z)) : "no room to write it");
			break;
		}
		for (int k = 0; k < best; k++) {
			if (hasExtension(st.m_filename, kinds[k])) {
				best = k;
				snprintf(image, imageSize, "%s", path);
			}
		}
	}
	mz_zip_reader_end(&z);
	fclose(f);
	if (ok && !image[0]) {
		snprintf(error, errorSize, "no disc image in the zip");
		ok = false;
	}
	if (!ok) zipRemove(folder);
	return ok;
}

void zipRemove(const char* folder) {
	DIR* d = opendir(folder);
	if (!d) return;
	struct dirent* e;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		char path[4096];
		snprintf(path, sizeof path, "%s/%s", folder, e->d_name);
		struct stat st;
		if (!lstat(path, &st) && S_ISDIR(st.st_mode)) zipRemove(path);
		else unlink(path);
	}
	closedir(d);
	rmdir(folder);
}

uint64_t zipMemoryAvailable(void) {
	FILE* f = fopen("/proc/meminfo", "r");
	if (!f) return 0;
	char line[256];
	uint64_t kb = 0;
	while (fgets(line, sizeof line, f)) {
		if (sscanf(line, "MemAvailable: %lu kB", (unsigned long*) &kb) == 1) break;
	}
	fclose(f);
	return kb * 1024;
}

void zipRemoveStale(const char* base) {
	DIR* d = opendir(base);
	if (!d) return;
	struct dirent* e;
	while ((e = readdir(d))) {
		int pid;
		char rest;
		if (sscanf(e->d_name, "armpsx-zip-%d%c", &pid, &rest) != 1 || pid <= 0) continue;
		if (pid == (int) getpid() || !(kill(pid, 0) && errno == ESRCH)) continue;
		char path[4096];
		snprintf(path, sizeof path, "%s/%s", base, e->d_name);
		zipRemove(path);
	}
	closedir(d);
}

// The disc unpacked into RAM: its files, each in BLOCK-sized blocks compressed with LZ4
enum { BLOCK = 65536 };
#define MEM_FOLDER "/armpsx-zip-memory"

struct MemFile {
	char path[1024];
	uint64_t size;
	char** blocks;  // each malloc'ed, LZ4-compressed (a block that doesn't compress is kept as it is)
	int* lengths;   // its compressed length (BLOCK or the last block's size when kept as it is)
	size_t count;
};

static struct MemFile* memFiles;
static size_t memCount;

struct Unpacking {
	struct MemFile* file;
	unsigned char block[BLOCK];
	size_t fill;
	uint64_t used, limit;
	bool full;
};

static bool keepBlock(struct Unpacking* u) {
	struct MemFile* m = u->file;
	int n = (int) u->fill, cap = LZ4_compressBound(BLOCK);
	char* out = malloc((size_t) cap);
	if (!out) return false;
	int len = LZ4_compress_default((const char*) u->block, out, n, cap);
	if (len <= 0 || len >= n) {
		memcpy(out, u->block, (size_t) n);
		len = -n;  // (kept as it is)
	}
	char* fit = realloc(out, (size_t) (len < 0 ? -len : len));
	if (fit) out = fit;
	char** blocks = realloc(m->blocks, (m->count + 1) * sizeof *blocks);
	int* lengths = blocks ? realloc(m->lengths, (m->count + 1) * sizeof *lengths) : NULL;
	if (blocks) m->blocks = blocks;
	if (lengths) m->lengths = lengths;
	if (!blocks || !lengths) {
		free(out);
		return false;
	}
	m->blocks[m->count] = out;
	m->lengths[m->count++] = len;
	u->used += (uint64_t) (len < 0 ? -len : len);
	u->fill = 0;
	if (u->used > u->limit) u->full = true;
	return !u->full;
}

static size_t writeBlocks(void* opaque, mz_uint64 offset, const void* buf, size_t n) {
	(void) offset;
	struct Unpacking* u = opaque;
	const unsigned char* p = buf;
	size_t left = n;
	while (left) {
		size_t take = BLOCK - u->fill < left ? BLOCK - u->fill : left;
		memcpy(u->block + u->fill, p, take);
		u->fill += take;
		p += take;
		left -= take;
		u->file->size += take;
		if (u->fill == BLOCK && !keepBlock(u)) return 0;
	}
	return n;
}

void zipFreeCompressed(void) {
	for (size_t i = 0; i < memCount; i++) {
		for (size_t b = 0; b < memFiles[i].count; b++) free(memFiles[i].blocks[b]);
		free(memFiles[i].blocks);
		free(memFiles[i].lengths);
	}
	free(memFiles);
	memFiles = NULL;
	memCount = 0;
}

bool zipUnpackCompressed(const char* zip, uint64_t limit, char* image, size_t imageSize, char* error, size_t errorSize, uint64_t* used) {
	static const char* const kinds[] = { ".m3u", ".cue", ".ccd", ".mds", ".pbp", ".ecm" };
	mz_zip_archive z;
	FILE* f;
	error[0] = image[0] = 0;
	if (!open(&z, &f, zip)) {
		snprintf(error, errorSize, "can't read the zip");
		return false;
	}
	zipFreeCompressed();
	mz_uint files = mz_zip_reader_get_num_files(&z);
	for (mz_uint i = 0; i < files; i++) {
		mz_zip_archive_file_stat st;
		if (mz_zip_reader_file_stat(&z, i, &st) && hasExtension(st.m_filename, ".chd")) {
			mz_zip_reader_end(&z);
			fclose(f);
			return false;
		}
	}
	memFiles = calloc(files ? files : 1, sizeof *memFiles);
	struct Unpacking* u = malloc(sizeof *u);
	bool ok = memFiles && u;
	int best = (int) (sizeof kinds / sizeof *kinds);
	if (u) {
		u->used = 0;
		u->limit = limit;
		u->full = false;
	}
	for (mz_uint i = 0; ok && i < files; i++) {
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
		struct MemFile* m = &memFiles[memCount++];
		snprintf(m->path, sizeof m->path, MEM_FOLDER "/%s", st.m_filename);
		u->file = m;
		u->fill = 0;
		ok = mz_zip_reader_extract_to_callback(&z, i, writeBlocks, u, 0) && (!u->fill || keepBlock(u));
		if (!ok) {
			if (u->full) snprintf(error, errorSize, "it needs more RAM than is free, even compressed");
			else snprintf(error, errorSize, "can't unpack %s", st.m_filename);
			break;
		}
		for (int k = 0; k < best; k++) {
			if (hasExtension(st.m_filename, kinds[k])) {
				best = k;
				snprintf(image, imageSize, "%s", m->path);
			}
		}
	}
	if (u) *used = u->used;
	free(u);
	mz_zip_reader_end(&z);
	fclose(f);
	if (ok && !image[0]) {
		snprintf(error, errorSize, "no disc image in the zip");
		ok = false;
	}
	if (!ok) {
		zipFreeCompressed();
		if (!error[0]) snprintf(error, errorSize, "not enough memory");
	}
	return ok;
}

// A reader of one: its place, and the block last decompressed
struct MemReader {
	const struct MemFile* file;
	uint64_t at;
	size_t cached;
	unsigned char block[BLOCK];
};

static ssize_t memRead(void* cookie, char* buf, size_t n) {
	struct MemReader* r = cookie;
	const struct MemFile* m = r->file;
	size_t done = 0;
	while (done < n && r->at < m->size) {
		size_t b = (size_t) (r->at / BLOCK), off = (size_t) (r->at % BLOCK);
		size_t bytes = b + 1 == m->count ? (size_t) (m->size - (uint64_t) b * BLOCK) : BLOCK;
		if (r->cached != b) {
			int len = m->lengths[b];
			if (len < 0) memcpy(r->block, m->blocks[b], (size_t) -len);
			else if (LZ4_decompress_safe(m->blocks[b], (char*) r->block, len, BLOCK) != (int) bytes) return -1;
			r->cached = b;
		}
		size_t take = bytes - off < n - done ? bytes - off : n - done;
		memcpy(buf + done, r->block + off, take);
		done += take;
		r->at += take;
	}
	return (ssize_t) done;
}

static int memSeek(void* cookie, off64_t* offset, int whence) {
	struct MemReader* r = cookie;
	int64_t at = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (int64_t) r->at : (int64_t) r->file->size;
	at += *offset;
	if (at < 0) return -1;
	r->at = (uint64_t) at;
	*offset = at;
	return 0;
}

static int memClose(void* cookie) {
	free(cookie);
	return 0;
}

FILE* zipOpen(const char* path, const char* mode) {
	if (strncmp(path, MEM_FOLDER "/", sizeof MEM_FOLDER) || strchr(mode, 'w') || strchr(mode, 'a')) return NULL;
	for (size_t i = 0; i < memCount; i++) {
		if (strcmp(memFiles[i].path, path)) continue;
		struct MemReader* r = malloc(sizeof *r);
		if (!r) return NULL;
		r->file = &memFiles[i];
		r->at = 0;
		r->cached = (size_t) -1;
		cookie_io_functions_t io = { memRead, NULL, memSeek, memClose };
		FILE* f = fopencookie(r, mode, io);
		if (!f) free(r);
		return f;
	}
	return NULL;
}
