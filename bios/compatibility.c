/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 * Public retail-PS1 API behavior from psx-spx/kernelbios. Keep these wrappers
 * separate from the BIOS's safe internal C helpers: games can rely on retail
 * libc bugs, but the filesystem must not use a faulty memcmp for validation.
 */
#include "kernel.h"

int biosCompare(const uint8_t* a, const uint8_t* b, int n) {
 if (!a || !b || n <= 0) return 0;
 while (n--) { if (*a++ != *b++) return (int)*a - (int)*b; }
 return 0;
}
void* biosMove(uint8_t* d, const uint8_t* s, int n) {
 if (!d || n <= 0) return d;
 if ((uintptr_t)d >= (uintptr_t)s + (uint32_t)n) {
  for (int i=n; i>=0; i--) d[i]=s[i];
 } else { for (int i=0; i<n; i++) d[i]=s[i]; }
 return d;
}
void* biosSet(void* d, int c, int n) { return n <= 0 ? NULL : memset(d,c,(size_t)n); }
const void* biosCopy(const void* s, void* d, int n) {
 if (s && n>0) {
  const uint8_t* source=s; uint8_t* destination=d;
  // Retail bcopy rejects a null source, not a null destination. Do not route
  // this public quirk through the internal memcpy's destination guard.
  while (n-->0) *destination++=*source++;
 }
 return s;
}
void* biosZero(void* d, int n) { return biosSet(d,0,n); }
char* biosPbrk(const char* s, const char* set) {
 char* p=strpbrk(s,set); return p ? p : s && *s ? (char*)s : NULL;
}
int biosStrcmp(const char* a,const char* b) {
 if (!a || !b) return a==b ? 0 : a ? 1 : -1;
 while (*a && *a==*b) a++,b++;
 return (int)(int8_t)*a-(int)(int8_t)*b;
}
int biosStrncmp(const char* a,const char* b,int n) {
 if (!a || !b) return a==b ? 0 : a ? 1 : -1;
 for (;n>0;n--,a++,b++) if (*a != *b || !*a) return (int)(int8_t)*a-(int)(int8_t)*b;
 return 0;
}
char* biosStrtok(const char* s,const char* separators) {
 static char copy[256]; static char* next;
 if (s) { strncpy(copy,s,255); copy[255]=0; next=copy; }
 if (!next || !*next) return NULL;
 char* result=next;
 while (*next && !strchr(separators,*next)) next++;
 if (*next) {
  *next++=0;
  if (separators && separators[0] && !separators[1]) while (*next==separators[0]) next++;
 }
 return result;
}
static uint32_t number(const char* s,char** end,int base,bool sign,bool atoiPrefix) {
 if (!s) return 0;
 while (*s==' ' || (*s>=9 && *s<=13)) s++;
 bool negative=sign && *s=='-'; if (negative) s++;
 if (base<2 || base>36) base=10;
 if (s[0]=='0' && (s[1]=='x' || s[1]=='X')) base=16,s+=2;
 else if (s[0]=='0' && (s[1]=='b' || s[1]=='B')) base=2,s+=2;
 else if (atoiPrefix && *s=='0') base=8,s++;
 else if (!atoiPrefix && (*s=='o' || *s=='O')) base=8,s++;
 uint32_t v=0;
 for (int d;(d=todigit(*s))<base;s++) v=v*(uint32_t)base+(uint32_t)d;
 if (end) *end=(char*)s;
 return negative ? 0u-v : v;
}
uint32_t biosStrtoul(const char* s,char** end,int base) { return number(s,end,base,false,false); }
int32_t biosStrtol(const char* s,char** end,int base) { return (int32_t)number(s,end,base,true,false); }
int biosAtoi(const char* s) { return (int32_t)number(s,NULL,10,true,true); }
char* biosAtob(const char* s,int* out) { char* end=NULL; *out=biosStrtol(s,&end,10); return end; }
void* biosLsearch(const void* key,const void* base,const size_t* count,size_t width,int(*cmp)(const void*,const void*)) {
 const uint8_t* b=base;
 for (size_t i=0;i<*count;i++) if (!cmp(key,b+i*width)) return (void*)(b+i*width);
 return NULL;
}
void biosQsort(void* base,size_t count,size_t width,int(*cmp)(const void*,const void*)) {
 void* temporary=malloc(width);
 if (!temporary) return;
 qsort(base,count,width,cmp);
 free(temporary);
}
// Coprocessor-1 instructions are deliberately unsupported on a retail R3000A.
void biosFloatingPoint(void) { __asm__ volatile(".word 0x44800000"); systemError(0x40,0x2c); }
void biosUnresolved(void) { deliverEvent(0xf0000010,0x1000); systemError(0x40,0); }

struct CircularBuffer { uint32_t flags; uint8_t *start,*end; uint8_t data[256]; };
int circPut(int c,struct CircularBuffer* b) {
 if (!b->start || !b->end) b->start=b->end=b->data;
 uint8_t* next=b->end+1;
 if (next==b->data+256) next=b->data;
 if (next==b->start) return 0;
 *b->end=(uint8_t)c; b->end=next; return 1;
}
int circGet(struct CircularBuffer* b) {
 if (!b->start || b->start==b->end) return -1;
 int c=*b->start++;
 if (b->start==b->data+256) b->start=b->data;
 return c;
}
int cdevInput(struct CircularBuffer* b,int c) {
 if (!(b->flags & 1)) {
  if (c==0x13) { b->flags|=2; return 0; }
  if (c==0x11) { b->flags&=~2u; return 0; }
  if (c==3) { b->flags|=4; return 0; }
 }
 return circPut(c,b);
}

void biosReboot(void) { ((void(*)(void))0xbfc00000)(); for (;;) {} }
void biosInitVariables(void) {
 // Boot-only entry point: do not zero code, tables or caller RAM.
 extern uint8_t __bss_start[], __bss_end[];
 memset(__bss_start,0,(size_t)(__bss_end-__bss_start));
}

void biosFree(void* p) { REG32((uintptr_t)p-4) |= 1; }
void* biosRealloc(void* p,size_t size) {
 if (!p) return malloc(size);
 if (!size) { biosFree(p); return NULL; }
 void* q=malloc(size);
 if (q) { memcpy(q,p,size); biosFree(p); }
 return q;
}
