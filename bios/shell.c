/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 * An original browser for documented retail BIOS functions.
 * Text is Chakra Petch (OFL); no Sony interface, graphics or audio are used.
 */
#include "kernel.h"
#include "shell-font.h"

enum { UP=0x10, DOWN=0x40, LEFT=0x80, RIGHT=0x20, CROSS=0x4000, CIRCLE=0x2000, TRIANGLE=0x1000, START=8, SELECT=1 };
static uint8_t pad[34];
static struct DirEntry entries[15];
static int count, selected, port, page, action, home;
static bool deleted;
static const char* notice;
static uint8_t copyBuffer[128];
static volatile uint32_t frames;

static void frame(void) { frames++; }
static void waitFrame(void) { uint32_t n=frames; while (frames==n) {} }
static void command(uint32_t v) { while (!(GPU_STATUS & 0x04000000)) {} GPU_DATA=v; }
static void rectangle(int x,int y,int w,int h,uint32_t colour) {
 command(0x60000000|colour); GPU_DATA=(uint32_t)y<<16|(uint32_t)x; GPU_DATA=(uint32_t)h<<16|(uint32_t)w;
}
static void text(int x,int y,const char* s,uint32_t colour) {
 for (;s && *s && x<312;s++,x+=8) {
  unsigned c=(uint8_t)*s; if (c<32 || c>126) c='?';
  for (int row=0;row<12;row++) {
   uint8_t bits=shellFont[c-32][row];
   for (int i=0;i<8;) {
    if (!(bits & (1u<<i))) { i++; continue; }
    int start=i; while (i<8 && (bits & (1u<<i))) i++;
    rectangle(x+start,y+row,i-start,1,colour);
   }
  }
 }
}
static void path(char* out,int slot,const char* name) {
 strcpy(out,slot ? "bu10:" : "bu00:");
 if (name) { strncpy(out+5,name,20); out[25]=0; }
}
static void refresh(void) {
 char name[32]; path(name,port,"*"); selected=0; count=0;
 cardSetFindMode(deleted);
 struct DirEntry entry;
 struct DirEntry* found=fileFirst(name,&entry);
 while (found && count<15) { entries[count++]=entry; found=fileNext(&entry); }
 cardSetFindMode(0);
}
static void copySave(void) {
 char from[32],to[32]; path(from,port,entries[selected].name); path(to,port^1,entries[selected].name);
 int src=fileOpen(from,FILE_READ);
 if (src<0) { notice="Cannot open source save"; return; }
 int dst=fileOpen(to,FILE_WRITE|FILE_CREATE|((entries[selected].size/8192)<<16));
 if (dst<0) { fileClose(src); notice=lastError==EEXIST ? "Destination already has this save" : "Destination unavailable or full"; return; }
 bool ok=true;
 for (uint32_t n=0;n<entries[selected].size;n+=128) {
  if (fileRead(src,copyBuffer,128)!=128 || fileWrite(dst,copyBuffer,128)!=128) { ok=false; break; }
 }
 fileClose(src); fileClose(dst);
 // Remove an incomplete new file; never replace an existing destination save.
 if (!ok) fileErase(to);
 notice=ok ? "Save copied to the other card" : "Copy failed - source unchanged";
}
static void destructive(void) {
 char name[32]; path(name,port,action==2 ? NULL : entries[selected].name);
 bool ok=action==2 ? fileFormat(name) : fileErase(name);
 notice=ok ? "Operation complete" : "Operation failed";
 page=1; refresh();
}
static void audio(int op,int track) {
 if (!cdBrowserAudio(op,track)) notice="Audio CD command failed";
 else notice=op==3 ? "Playing audio track" : op==9 ? "Paused" : "Stopped";
}
static void draw(int track) {
 command(0x020f0b08); GPU_DATA=0; GPU_DATA=240u<<16|320;
 text(12,8,"armPSX Open BIOS",0xf0d8c0);
 if (page==0) {
  static const char* const items[]={"Memory card 1","Memory card 2","Audio CD","Boot game disc"};
  for (int i=0;i<4;i++) { if (home==i) rectangle(8,43+i*24,304,20,0x5b3520); text(16,46+i*24,items[i],0xffffff); }
  text(12,178,"X: select   O: back",0xc0b0a0);
 } else if (page==1) {
  text(12,28,port ? "CARD 2" : "CARD 1",0xd0b090);
  text(100,28,deleted ? "Deleted saves" : "Saved games",0xd0b090);
  if (!count) text(12,64,"No matching saves / card unavailable",0xffffff);
  int first=selected>=10 ? selected-9 : 0;
  for (int i=first;i<count && i<first+10;i++) {
   int y=46+(i-first)*13;
   if (i==selected) rectangle(8,y,304,13,0x5b3520);
   char name[21]; memcpy(name,entries[i].name,20); name[20]=0; text(12,y,name,0xffffff);
  }
  text(12,180,deleted ? "X: recover   SELECT: live saves" : "X: actions   SELECT: deleted saves",0xc0b0a0);
  text(12,195,"START: format   O: back",0xc0b0a0);
 } else if (page==2) {
  text(12,50,"X: copy save to the other card",0xffffff);
  text(12,74,"TRIANGLE: delete this save",0xffffff);
  text(12,98,"O: cancel",0xffffff);
 } else if (page==3) {
  text(12,56,action==2 ? "FORMAT THIS CARD?" : "Delete the selected save?",0xffffff);
  if (action==2) text(12,72,"All saves on this card will be erased.",0xffffff);
  text(12,90,"X: confirm   O: cancel",0xffffff);
 } else {
  char digit[4]={(char)('0'+track/10),(char)('0'+track%10),0};
  text(12,48,"Audio CD - track",0xffffff); text(160,48,digit,0xffffff);
  text(12,80,"LEFT / RIGHT: choose track",0xc0b0a0);
  text(12,104,"X: play   START: pause",0xc0b0a0);
  text(12,128,"TRIANGLE: stop   O: back",0xc0b0a0);
 }
 if (notice) text(12,220,notice,0x80d0ff);
}

void browser(void) {
 bool pal=REG8(0xbfc7ff50)=='E';
 GPU_STATUS=0; GPU_STATUS=0x03000001; GPU_STATUS=pal ? 0x08000009 : 0x08000001;
 GPU_STATUS=0x05000000; GPU_STATUS=0x06c60260; GPU_STATUS=pal ? 0x07045024 : 0x07040010;
 const uint32_t setup[]={0xe1000400,0xe2000000,0xe3000000,0xe403bd3f,0xe5000000,0xe6000000};
 for (unsigned i=0;i<sizeof setup/sizeof *setup;i++) command(setup[i]);
 initPad(pad,sizeof pad,NULL,0); initCard(1); startCard();
 uint32_t tick=openEvent(0xf2000003,2,EVENT_MODE_CALLBACK,frame); enableEvent(tick);
 page=home=0; notice="Insert a disc or manage your cards";
 uint16_t previous=0; int track=1;
 leaveCritical(); draw(track); GPU_STATUS=0x03000000;
 for (;;) {
  waitFrame();
  uint16_t buttons=pad[0] ? 0 : (uint16_t)~(pad[2]|pad[3]<<8);
  uint16_t pressed=buttons & ~previous; previous=buttons;
  if (!pressed) continue;
  notice=NULL;
  if (pressed&CIRCLE) { page=page==2 || page==3 ? 1 : 0; }
  else if (page==0) {
   if (pressed&UP) home=(home+3)%4;
   if (pressed&DOWN) home=(home+1)%4;
   if (pressed&CROSS) {
    if (home<2) { port=home; page=1; deleted=false; refresh(); }
    else if (home==2) { page=4; cdBrowserAudio(0,0); }
    else biosReboot();
   }
  } else if (page==1) {
   if (count && (pressed&UP)) selected=(selected+count-1)%count;
   if (count && (pressed&DOWN)) selected=(selected+1)%count;
   if (pressed&SELECT) { deleted=!deleted; refresh(); }
   if (pressed&START) { action=2; page=3; }
   else if (count && (pressed&CROSS)) {
    if (deleted) {
     char name[32]; path(name,port,entries[selected].name);
     notice=fileUndelete(name) ? "Save recovered" : "Save cannot be recovered"; refresh();
    } else page=2;
   }
  } else if (page==2) {
   if (pressed&CROSS) { copySave(); page=1; }
   if (pressed&TRIANGLE) { action=1; page=3; }
  } else if (page==3) { if (pressed&CROSS) destructive(); }
  else {
   if ((pressed&LEFT) && track>1) track--;
   if ((pressed&RIGHT) && track<99) track++;
   if (pressed&CROSS) audio(3,track);
   if (pressed&START) audio(9,track);
   if (pressed&TRIANGLE) audio(8,track);
  }
  draw(track);
 }
}
