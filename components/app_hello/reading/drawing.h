// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "game.h"
#define RGB(c) ((((c)>>8)&0xf800)|(((c)>>5)&0x07e0)|(((c)>>3)&31))
enum {
    CREAM=RGB(0xfff8e7), WHITE=0xffff, INK=RGB(0x10294b), GUIDE=RGB(0xeadfc7),
    SUN=RGB(0xffb314), GOLD=RGB(0xf79a15), MINT=RGB(0x11b9a6), SOFT=RGB(0xdefaf0),
    GREEN=RGB(0x0ca87e), STONE=RGB(0xbab8b0), CORAL=RGB(0xff7859)
};
typedef uint16_t *canvas_t;
void disk(canvas_t p,int x,int y,int radius,int color);
void line(canvas_t p,int x,int y,int xx,int yy,int r,int color);
void box(canvas_t p,int x,int y,int w,int h,int r,int color);
void letter(canvas_t p,const card_t *card,int x,int y,int width,unsigned until,int color);
bool picture(canvas_t p,const char *word,int x,int y);
