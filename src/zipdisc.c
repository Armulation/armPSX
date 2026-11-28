/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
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
