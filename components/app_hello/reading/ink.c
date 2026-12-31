// SPDX-License-Identifier: Apache-2.0
#include "drawing.h"
#include <stdlib.h>
#include <string.h>

static void span(canvas_t p,int x,int y,int end,int color)
{
    if ((unsigned)y>=480) return;
    if (x<0) x=0;
    if (end>=480) end=479;
    for (int i=x;i<=end;i++) p[y*480+i]=(uint16_t)color;
}

void disk(canvas_t p,int x,int y,int r,int color)
{
    for (int i=0,d=r;i<=r;i++) {
        while (d*d+i*i>r*r) d--;
        span(p,x-d,y-i,x+d,color);
        if (i) span(p,x-d,y+i,x+d,color);
    }
}

void line(canvas_t p,int x,int y,int xx,int yy,int r,int color)
{
    int dx=xx-x,dy=yy-y;
    int n=abs(dx)>abs(dy) ? abs(dx) : abs(dy);
    // Closely spaced circular nibs follow each segment without gaps.
    int step=r>=5 ? r/3 : 1;
    for (int i=0;i<n;i+=step) disk(p,x+i*dx/n,y+i*dy/n,r,color);
    disk(p,xx,yy,r,color);
}

void box(canvas_t p,int x,int y,int w,int h,int r,int color)
{
    for (int i=0;i<h;i++) {
        int d=i<r ? r-i : (i>=h-r ? i-h+r+1 : 0);
        int a=r;
        while (a*a+d*d>r*r) a--;
        span(p,x+r-a,y+i,x+w-1-r+a,color);
    }
}

static int distance(const uint8_t *pt)
{
    int dx=abs(pt[0]-pt[2]),dy=abs(pt[1]-pt[3]);
    return (dx>dy ? dx+dy/2 : dy+dx/2)+1;
}

static void trace(canvas_t p,const uint8_t *pts,int count,int x,int y,int w,int r,int color,int progress)
{
    int total=0;
    for (int i=1;i<count;i++) total+=distance(pts+2*i-2);
    int remaining=total*progress/256;
    int px=x+pts[0]*w/256,py=y+pts[1]*w/256;
    disk(p,px,py,r,color);
    for (int i=1;i<count && remaining>0;i++,pts+=2) {
        int len=distance(pts);
        int nx=x+pts[2]*w/256,ny=y+pts[3]*w/256;
        if (remaining<len) {
            nx=px+(nx-px)*remaining/len;
            ny=py+(ny-py)*remaining/len;
        }
        line(p,px,py,nx,ny,r,color);
        px=nx; py=ny; remaining-=len;
    }
}

// Progress unit is 1/256 of one stroke. Entire words share one timeline.
void letter(canvas_t p,const card_t *card,int x,int y,int width,unsigned until,int color)
{
    const uint8_t *ptr=card->paths;
    int side=width/(int)card->length;
    x-=width/2;
    y-=side/2;
    for (unsigned i=0;i<card->length;i++,x+=side) {
        unsigned strokes=*ptr++;
        int r=side/(strokes>15 ? 49 : strokes>10 ? 37 : 29);
        if (r<1) r=1;
        for (unsigned j=0;j<strokes;j++) {
            if (!until) return;
            unsigned count=*ptr++, portion=until>=256 ? 256 : until;
            trace(p,ptr,(int)count,x,y,side,r,color,(int)portion);
            until-=portion;
            ptr+=count*2;
        }
    }
}

static int u16(const uint8_t *p) { return p[0]+256*p[1]; }

static bool sprite(canvas_t p,const uint8_t *src,size_t n,int x,int y)
{
    if (n<34) return false;
    int width=src[0],height=src[1];
    if (!width || !height || width>240 || height>170) return false;
    int scale=height<=85 ? 2 : 1;
    int left=x-width*scale/2,top=y-height*scale/2;
    if (left<0 || top<0 || left+width*scale>480 || top+height*scale>480) return false;
    int cursor=0;
    for (size_t i=34;i<n;i++) {
        int run=1+(src[i]&15);
        if (cursor+run>width*height) return false;
        int color=u16(src+2+2*(src[i]>>4));
        for (int j=0;j<run;j++,cursor++) {
            int start=left+(cursor%width)*scale,row=top+(cursor/width)*scale;
            for (int dy=0;dy<scale;dy++) span(p,start,row+dy,start+scale-1,color);
        }
    }
    return cursor==width*height;
}

bool picture(canvas_t p,const char *word,int x,int y)
{
    const char *numbers="零一二三四五六七八九十";
    const char *num=strstr(numbers,word);
    if (num && strlen(word)==3) {
        int n=(int)(num-numbers)/3;
        if (!n) {
            box(p,x-80,y-42,160,84,36,GUIDE);
            box(p,x-75,y-37,150,74,33,CREAM);
        }
        for (int i=0;i<n;i++) {
            int row=i/5, columns=n>5 ? (row ? n-5 : 5) : n;
            int step=n>5 ? 46 : 57;
            disk(p,x+step*(i%5)-(columns-1)*step/2,y+(n>5 ? row*55-27 : 0),
                 n>5 ? 19 : 24,row ? MINT : CORAL);
        }
        return true;
    }
    if (!strcmp(word,"小") || !strcmp(word,"大")) {
        bool small=!strcmp(word,"小");
        disk(p,x-53,y+40,19,small ? CORAL : GUIDE);
        disk(p,x+39,y+6,53,small ? GUIDE : CORAL);
        int a=small ? x-53 : x+39,b=small ? y+5 : y-60;
        line(p,a-10,b-10,a,b,5,INK);
        line(p,a+10,b-10,a,b,5,INK);
        return true;
    }
    size_t bytes=0;
    const uint8_t *art=port_pictures(&bytes);
    if (strlen(word)==6 && (!strncmp(word,"小",3) || !strncmp(word,"大",3) ||
                              !strcmp(word,"白云") || !strcmp(word,"红花"))) word+=3;
    if (strlen(word)==6 && !memcmp(word,word+3,3)) word+=3;
    if (!strcmp(word,"苹果") || !strcmp(word,"西瓜")) word+=3;
    if (!strcmp(word,"太阳")) word="日";
    if (!strcmp(word,"月亮")) word="月";
    while (art && bytes>=10) {
        unsigned n=(unsigned)u16(art+8);
        if (n>bytes-10) return false;
        if (!strncmp((const char *)art,word,8)) return sprite(p,art+10,n,x,y);
        art+=10+n;
        bytes-=10+n;
    }
    return false;
}
