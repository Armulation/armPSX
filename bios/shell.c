/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 * An original browser for documented retail BIOS functions.
 * Text uses Chakra Petch (OFL) and the bundled Shinonome font.
 * Save artwork comes from user card data; no Sony shell assets are bundled.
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
static uint8_t saveHeader[128],saveIcons[3][128];
static int iconFrames;
static unsigned backY;
static volatile int pendingPage=-1;
static volatile uint32_t frames;
static struct BrowserAudio playing;
static bool audioReady;
static void queryAudio(int* track) {
 audioReady=cdBrowserQuery(&playing);
 if (!audioReady) return;
 if (*track<playing.first) *track=playing.first;
 if (*track>playing.last) *track=playing.last;
}
static void number(char* out,int value) { out[0]='0'+value/10; out[1]='0'+value%10; out[2]=0; }

static void frame(void) {
 frames++;
 // Flip in the vblank callback, before the slower pad/card IRQ work. The
 // main loop can resume after active display has already begun.
 if (pendingPage>=0) { GPU_STATUS=0x05000000 | (unsigned)pendingPage<<10; pendingPage=-1; }
}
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
// Read icon/title data only from the selected save. The browser bundles no
// game artwork; malformed or non-SC payloads retain the filename-only view.
static void loadPreview(void) {
 iconFrames=0;
 if (deleted || !count) return;
 char name[32]; path(name,port,entries[selected].name);
 int fd=fileOpen(name,FILE_READ); if (fd<0) return;
 if (fileRead(fd,saveHeader,128)==128 && saveHeader[0]=='S' && saveHeader[1]=='C' && saveHeader[2]>=0x11 && saveHeader[2]<=0x13) {
  int n=saveHeader[2]&15;
  if (fileRead(fd,saveIcons,n*128)==n*128) iconFrames=n;
 }
 fileClose(fd);
}
static void drawPreview(bool pal) {
 if (!iconFrames) return;
 unsigned period=iconFrames==2 ? (pal ? 16 : 19) : (pal ? 11 : 13);
 const uint8_t* bitmap=saveIcons[(frames/period)%iconFrames];
 for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
  unsigned nibble=(bitmap[y*8+x/2]>>((x&1)*4))&15;
  unsigned colour=saveHeader[96+nibble*2]|saveHeader[97+nibble*2]<<8;
  if (!colour) continue;
  uint32_t rgb=((colour&31)<<3)|((colour&0x3e0)<<6)|((colour&0x7c00)<<9);
  rectangle(260+x*2,50+y*2,2,2,rgb);
 }
 int x=12,y=150;
 for (unsigned i=4;i<68 && saveHeader[i] && y<=166;) {
  unsigned c=saveHeader[i++];
  if ((c>=0x81 && c<=0x9f) || (c>=0xe0 && c<=0xef)) {
   if (i>=68 || !saveHeader[i]) break;
   unsigned trail=saveHeader[i++],code=c<<8|trail;
   uint32_t address=trail>=0x40 && trail<=0xfc && trail!=0x7f ? kanjiAddress(code) : 0xffffffff;
   if (x+16>304) { x=12; y+=16; }
   if (y>166) break;
   if (address!=0xffffffff) {
    const uint8_t* glyph=(const uint8_t*)address;
    for (int row=0;row<15;row++) for (int bit=0;bit<16;bit++)
     if (glyph[row*2+bit/8] & (0x80>>(bit&7))) rectangle(x+bit,y+row,1,1,0xffffff);
   } else text(x,y,"?",0xffffff);
   x+=16;
  } else {
   if (x+8>304) { x=12; y+=16; }
   if (y>166) break;
   char letter[2]={c>=32 && c<127 ? c : '?',0}; text(x,y,letter,0xffffff); x+=8;
  }
 }
}
static void refresh(void) {
 char name[32]; path(name,port,"*"); selected=0; count=0;
 cardSetFindMode(deleted);
 struct DirEntry entry;
 struct DirEntry* found=fileFirst(name,&entry);
 while (found && count<15) { entries[count++]=entry; found=fileNext(&entry); }
 cardSetFindMode(0);
 loadPreview();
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
 // Draw into the other 320x240 VRAM page; publish only a completed frame.
 backY^=256;
 command(0xe3000000 | backY<<10);
 command(0xe4000000 | (backY+239)<<10 | 319);
 command(0xe5000000 | backY<<11);
 command(0x020f0b08); GPU_DATA=backY<<16; GPU_DATA=240u<<16|320;
 text(12,8,"armPSX Open BIOS",0xf0d8c0);
 if (page==0) {
  static const char* const items[]={"Memory card 1","Memory card 2","Audio CD","Boot game disc"};
  for (int i=0;i<4;i++) { if (home==i) rectangle(8,43+i*24,304,20,0x5b3520); text(16,46+i*24,items[i],0xffffff); }
  text(12,178,"X: select   O: back",0xc0b0a0);
 } else if (page==1) {
  text(12,28,port ? "CARD 2" : "CARD 1",0xd0b090);
  text(100,28,deleted ? "Deleted saves" : "Saved games",0xd0b090);
  if (!count) text(12,64,"No matching saves / card unavailable",0xffffff);
  int first=selected>=7 ? selected-6 : 0;
  for (int i=first;i<count && i<first+7;i++) {
   int y=46+(i-first)*13;
   if (i==selected) rectangle(8,y,304,13,0x5b3520);
   char name[21]; memcpy(name,entries[i].name,20); name[20]=0; text(12,y,name,0xffffff);
  }
  drawPreview(REG8(0xbfc7ff50)=='E');
  text(12,190,deleted ? "X: recover   SELECT: live saves" : "X: actions   SELECT: deleted saves",0xc0b0a0);
  text(12,205,"START: format   O: back",0xc0b0a0);
 } else if (page==2) {
  text(12,50,"X: copy save to the other card",0xffffff);
  text(12,74,"TRIANGLE: delete this save",0xffffff);
  text(12,98,"O: cancel",0xffffff);
 } else if (page==3) {
  text(12,56,action==2 ? "FORMAT THIS CARD?" : "Delete the selected save?",0xffffff);
  if (action==2) text(12,72,"All saves on this card will be erased.",0xffffff);
  text(12,90,"X: confirm   O: cancel",0xffffff);
 } else {
  char digit[3],range[6],time[6]; number(digit,track);
  text(12,36,"Audio CD",0xffffff);
  if (!audioReady) text(12,58,"No readable disc",0xffffff);
  else {
   number(range,playing.first); range[2]='-'; number(range+3,playing.last);
   text(12,58,"Tracks",0xc0b0a0); text(76,58,range,0xffffff);
   text(12,80,"Selected",0xc0b0a0); text(92,80,digit,0xffffff);
   int first=track-2; if (first<playing.first) first=playing.first;
   for (int i=first;i<=playing.last && i<first+5;i++) {
    int x=12+(i-first)*54; number(digit,i);
    if (i==track) rectangle(x-2,100,26,16,0x5b3520);
    text(x,102,digit,0xffffff);
   }
   text(12,126,(playing.status&0x80) ? "Playing" : (playing.status&2) ? "Paused" : "Stopped",0xffffff);
   if (playing.position) {
    number(digit,playing.track); number(time,playing.minute); time[2]=':'; number(time+3,playing.second);
    text(92,126,digit,0xffffff); text(124,126,time,0xffffff);
   }
  }
  text(12,154,"LEFT / RIGHT: choose track",0xc0b0a0);
  text(12,176,"X: play   START: pause",0xc0b0a0);
  text(12,198,"TRIANGLE: stop   O: back",0xc0b0a0);
 }
 if (notice) text(12,220,notice,0x80d0ff);
 while (!(GPU_STATUS & 0x04000000)) {}
 pendingPage=(int)backY; while (pendingPage>=0) {}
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
 uint16_t previous=0; int track=1; uint32_t lastPoll=0,lastAnimation=0;
 leaveCritical(); draw(track); GPU_STATUS=0x03000000;
 for (;;) {
  waitFrame();
  uint16_t buttons=pad[0] ? 0 : (uint16_t)~(pad[2]|pad[3]<<8);
  uint16_t pressed=buttons & ~previous; previous=buttons;
  if (page==4 && frames-lastPoll>=(pal ? 50u : 60u)) {
   queryAudio(&track); lastPoll=frames; draw(track);
  }
  if (page==1 && iconFrames>1 && frames-lastAnimation>=(pal ? 11u : 13u)) {
   draw(track); lastAnimation=frames;
  }
  if (!pressed) continue;
  notice=NULL;
  if (pressed&CIRCLE) { page=page==2 || page==3 ? 1 : 0; }
  else if (page==0) {
   if (pressed&UP) home=(home+3)%4;
   if (pressed&DOWN) home=(home+1)%4;
   if (pressed&CROSS) {
    if (home<2) { port=home; page=1; deleted=false; refresh(); }
    else if (home==2) { page=4; cdBrowserAudio(0,0); queryAudio(&track); lastPoll=frames; }
    else biosReboot();
   }
  } else if (page==1) {
   int oldSelected=selected;
   if (count && (pressed&UP)) selected=(selected+count-1)%count;
   if (count && (pressed&DOWN)) selected=(selected+1)%count;
   if (selected!=oldSelected) loadPreview();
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
   if (audioReady && (pressed&LEFT) && track>playing.first) track--;
   if (audioReady && (pressed&RIGHT) && track<playing.last) track++;
   if (audioReady && (pressed&CROSS)) audio(3,track);
   if (pressed&START) audio(9,track);
   if (pressed&TRIANGLE) audio(8,track);
   queryAudio(&track); lastPoll=frames;
  }
  draw(track);
 }
}
