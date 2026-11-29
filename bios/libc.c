/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The C library calls the kernel's A0 table gives games. Lengths are signed: one of zero or less does
 * nothing (games pass negative ones), and so does a null destination. */

#include <stdarg.h>
#include "kernel.h"

void* memcpy(void* dst, const void* src, size_t n) {
	if (!dst) return NULL;
	if ((int) n <= 0) return dst;
	uint8_t* d = dst;
	const uint8_t* s = src;
	if (!(((uintptr_t) d | (uintptr_t) s | n) & 3)) {
		uint32_t* dw = dst;
		const uint32_t* sw = src;
		for (size_t i = 0; i < n / 4; i++) dw[i] = sw[i];
		return dst;
	}
	while (n--) *d++ = *s++;
	return dst;
}

void* memset(void* dst, int c, size_t n) {
	if (!dst) return NULL;
	if ((int) n <= 0) return dst;
	uint8_t* d = dst;
	if (!(((uintptr_t) d | n) & 3)) {
		uint32_t v = (uint8_t) c * 0x01010101u, *dw = dst;
		for (size_t i = 0; i < n / 4; i++) dw[i] = v;
		return dst;
	}
	while (n--) *d++ = (uint8_t) c;
	return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
	if (!dst) return NULL;
	if ((int) n <= 0) return dst;
	uint8_t* d = dst;
	const uint8_t* s = src;
	if (d < s) {
		while (n--) *d++ = *s++;
	} else {
		while (n--) d[n] = s[n];
	}
	return dst;
}

int memcmp(const void* a, const void* b, size_t n) {
	const uint8_t *x = a, *y = b;
	if ((int) n <= 0) return 0;
	for (size_t i = 0; i < n; i++) {
		if (x[i] != y[i]) return x[i] - y[i];
	}
	return 0;
}

void* memchr(const void* p, int c, size_t n) {
	const uint8_t* s = p;
	if ((int) n <= 0) return NULL;
	for (size_t i = 0; i < n; i++) {
		if (s[i] == (uint8_t) c) return (void*) (s + i);
	}
	return NULL;
}

void bcopy(const void* src, void* dst, size_t n) {
	memmove(dst, src, n);
}

void bzero(void* p, size_t n) {
	memset(p, 0, n);
}

int bcmp(const void* a, const void* b, size_t n) {
	return memcmp(a, b, n) != 0;
}

size_t strlen(const char* s) {
	size_t n = 0;
	if (!s) return 0;
	while (s[n]) n++;
	return n;
}

char* strcpy(char* d, const char* s) {
	char* r = d;
	if (!d || !s) return NULL;
	while ((*d++ = *s++)) {}
	return r;
}

char* strncpy(char* d, const char* s, size_t n) {
	char* r = d;
	if (!d || !s) return NULL;
	while (n && (*d = *s)) n--, d++, s++;
	while (n--) *d++ = 0;
	return r;
}

char* strcat(char* d, const char* s) {
	if (!d || !s) return NULL;
	strcpy(d + strlen(d), s);
	return d;
}

char* strncat(char* d, const char* s, size_t n) {
	if (!d || !s) return NULL;
	char* e = d + strlen(d);
	while (n-- && *s) *e++ = *s++;
	*e = 0;
	return d;
}

int strcmp(const char* a, const char* b) {
	if (!a || !b) return a == b ? 0 : a ? 1 : -1;
	while (*a && *a == *b) a++, b++;
	return (uint8_t) *a - (uint8_t) *b;
}

int strncmp(const char* a, const char* b, size_t n) {
	if (!a || !b) return a == b ? 0 : a ? 1 : -1;
	for (; n; n--, a++, b++) {
		if (*a != *b || !*a) return (uint8_t) *a - (uint8_t) *b;
	}
	return 0;
}

char* strchr(const char* s, int c) {
	if (!s) return NULL;
	for (;; s++) {
		if (*s == (char) c) return (char*) s;
		if (!*s) return NULL;
	}
}

char* strrchr(const char* s, int c) {
	const char* found = NULL;
	if (!s) return NULL;
	for (;; s++) {
		if (*s == (char) c) found = s;
		if (!*s) return (char*) found;
	}
}

// (an empty string isn't found; after a partial match the search goes on one past where it failed,
// missing some matches as on a console)
char* strstr(const char* s, const char* w) {
	if (!s || !w || !*w) return NULL;
	while (*s) {
		size_t k = 0;
		while (w[k] && s[k] == w[k]) k++;
		if (!w[k]) return (char*) s;
		if (!s[k]) return NULL;
		s += k + 1;
	}
	return NULL;
}

char* strpbrk(const char* s, const char* set) {
	for (; s && *s; s++) {
		if (strchr(set, *s)) return (char*) s;
	}
	return NULL;
}

size_t strspn(const char* s, const char* set) {
	size_t n = 0;
	while (s[n] && strchr(set, s[n])) n++;
	return n;
}

size_t strcspn(const char* s, const char* set) {
	size_t n = 0;
	while (s[n] && !strchr(set, s[n])) n++;
	return n;
}

char* strtok(char* s, const char* set) {
	static char* next;
	if (s) next = s;
	if (!next) return NULL;
	next += strspn(next, set);
	if (!*next) return next = NULL;
	char* start = next;
	next += strcspn(next, set);
	if (*next) *next++ = 0;
	else next = NULL;
	return start;
}

int toupper(int c) {
	return c >= 'a' && c <= 'z' ? c - 32 : c;
}

int tolower(int c) {
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int isspace(int c) {
	return c == ' ' || (c >= 9 && c <= 13);
}

int todigit(int c) {
	if (c >= '0' && c <= '9') return c - '0';
	c = tolower(c);
	if (c >= 'a' && c <= 'z') return c - 'a' + 10;
	return 9999999;
}

unsigned long strtoul(const char* s, char** end, int base) {
	unsigned long v = 0;
	while (isspace(*s)) s++;
	if (*s == '+') s++;
	if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2, base = 16;
	else if (base == 0 && s[0] == '0') base = 8;
	else if (base == 0) base = 10;
	for (int d; (d = todigit(*s)) < base; s++) v = v * (unsigned long) base + (unsigned long) d;
	if (end) *end = (char*) s;
	return v;
}

long strtol(const char* s, char** end, int base) {
	while (isspace(*s)) s++;
	bool negative = *s == '-';
	if (negative) s++;
	long v = (long) strtoul(s, end, base);
	return negative ? -v : v;
}

int atoi(const char* s) {
	return (int) strtol(s, NULL, 10);
}

long atol(const char* s) {
	return strtol(s, NULL, 10);
}

int atob(const char* s, int* result) {
	char* end;
	*result = (int) strtol(s, &end, 10);
	return end != s;
}

int abs(int v) {
	return v < 0 ? -v : v;
}

static uint32_t seed = 0x24040001;

int rand(void) {
	seed = seed * 1103515245 + 12345;
	return (int) ((seed >> 16) & 0x7fff);
}

void srand(unsigned s) {
	seed = s;
}

static void swapBytes(uint8_t* a, uint8_t* b, size_t n) {
	while (n--) {
		uint8_t t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

void qsort(void* base, size_t count, size_t size, int (*compare)(const void*, const void*)) {
	uint8_t* b = base;
	// (insertion sort: small arrays are all games give it)
	for (size_t i = 1; i < count; i++) {
		for (size_t j = i; j > 0 && compare(b + (j - 1) * size, b + j * size) > 0; j--) swapBytes(b + (j - 1) * size, b + j * size, size);
	}
}

void* lsearch(const void* key, void* base, size_t* count, size_t size, int (*compare)(const void*, const void*)) {
	uint8_t* b = base;
	for (size_t i = 0; i < *count; i++) {
		if (!compare(key, b + i * size)) return b + i * size;
	}
	memcpy(b + *count * size, key, size);
	return b + (*count)++ * size;
}

void* bsearch(const void* key, const void* base, size_t count, size_t size, int (*compare)(const void*, const void*)) {
	const uint8_t* b = base;
	size_t low = 0, high = count;
	while (low < high) {
		size_t mid = (low + high) / 2;
		int c = compare(key, b + mid * size);
		if (!c) return (void*) (b + mid * size);
		if (c < 0) high = mid;
		else low = mid + 1;
	}
	return NULL;
}

int dummy(void) {
	return 0;
}

// The console's characters, through B0(3Dh) as a game's would go (where an emulator's TTY can see them).
static void putChar(int c) {
	register int a0 __asm__("a0") = c;
	register int t1 __asm__("t1") = 0x3d;
	__asm__ volatile("la $t2, 0xb0\n\tjalr $t2\n\tnop" : "+r"(a0), "+r"(t1) : : "t0", "t2", "v0", "v1", "a1", "a2", "a3", "ra", "memory");
}

static void putNumber(uint32_t v, unsigned base, int width, bool zero, bool negative, bool upper) {
	char digits[12];
	int n = 0;
	do {
		uint32_t d = v % base;
		digits[n++] = (char) (d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10);
		v /= base;
	} while (v);
	if (negative) {
		if (zero) putChar('-');
		width--;
	}
	for (int i = n; i < width; i++) putChar(zero ? '0' : ' ');
	if (negative && !zero) putChar('-');
	while (n) putChar(digits[--n]);
}

int printf(const char* format, ...) {
	va_list args;
	va_start(args, format);
	for (const char* f = format; f && *f; f++) {
		if (*f != '%') {
			putChar(*f);
			continue;
		}
		f++;
		bool zero = *f == '0';
		int width = 0;
		while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
		while (*f == 'l' || *f == 'h') f++;
		switch (*f) {
		case 'd':
		case 'i': {
			int v = va_arg(args, int);
			putNumber(v < 0 ? (uint32_t) -v : (uint32_t) v, 10, width, zero, v < 0, false);
			break;
		}
		case 'u': putNumber(va_arg(args, uint32_t), 10, width, zero, false, false); break;
		case 'x': putNumber(va_arg(args, uint32_t), 16, width, zero, false, false); break;
		case 'X': putNumber(va_arg(args, uint32_t), 16, width, zero, false, true); break;
		case 'p': putNumber(va_arg(args, uint32_t), 16, 8, true, false, false); break;
		case 'c': putChar(va_arg(args, int)); break;
		case 's': {
			const char* s = va_arg(args, const char*);
			for (int n = (int) strlen(s); n < width; n++) putChar(' ');
			while (s && *s) putChar(*s++);
			break;
		}
		case 0: f--; break;
		default: putChar(*f); break;
		}
	}
	va_end(args);
	return 0;
}
