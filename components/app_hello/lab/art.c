// SPDX-License-Identifier: Apache-2.0
#include "art.h"
#include <stdlib.h>

// Normalized coordinates let the menu and the experiments share all artwork.
typedef struct { canvas_t p; int x,y,size; } icon_t;

static int scale(int v,int size) { return v*size/100; }

static void dot(icon_t a,int dx,int dy,int radius,int color)
{
    disk(a.p,a.x+scale(dx,a.size),a.y+scale(dy,a.size),scale(radius,a.size),color);
}

static void stroke(icon_t a,int x,int y,int xx,int yy,int r,int color)
{
    line(a.p,a.x+scale(x,a.size),a.y+scale(y,a.size),a.x+scale(xx,a.size),
         a.y+scale(yy,a.size),scale(r,a.size),color);
}

static void band(canvas_t p,int x,int y,int half,int color)
{
    if ((unsigned)y>=480) return;
    int start=x-half,end=x+half;
    if (start<0) start=0;
    if (end>=480) end=479;
    for (int i=start;i<=end;i++) p[y*480+i]=(uint16_t)color;
}

void lab_oval(canvas_t p,int x,int y,int rx,int ry,int color)
{
    int a=rx*rx,b=ry*ry;
    for (int i=0,w=rx;i<=ry;i++) {
        while (w*w*b>(b-i*i)*a) w--;
        band(p,x,y+i,w,color);
        if (i) band(p,x,y-i,w,color);
    }
}

void lab_star(canvas_t p,int x,int y,int r)
{
    for (int j=-r;j<=r;j++) {
        int a=r-abs(j);
        band(p,x,y+j,a*a/(2*r),WHITE);
    }
}

void lab_ball(canvas_t p,int x,int y,int size)
{
    icon_t a={p,x,y,size};
    dot(a,0,0,40,RGB(0xde4256));
    dot(a,-2,-5,35,RGB(0xff675f));
    stroke(a,-27,-12,-21,-23,4,RGB(0xffbf99));
    stroke(a,-21,-23,-12,-28,4,RGB(0xffbf99));
    stroke(a,-12,-28,-5,-29,4,RGB(0xffbf99));
    int face=RGB(0x652539);
    dot(a,-13,1,4,face);
    dot(a,13,1,4,face);
    stroke(a,-7,10,-2,14,2,face);
    stroke(a,-2,14,2,14,2,face);
    stroke(a,2,14,7,10,2,face);
}

void lab_bell(canvas_t p,int x,int y,int size,int swing)
{
    icon_t a={p,x,y,size};
    dot(a,0,-31,12,RGB(0xdd7f32));
    dot(a,0,-31,6,RGB(0xcbf2ff));
    dot(a,swing*2,29,11,RGB(0xbd4342));
    a.x+=swing;
    dot(a,0,-6,23,RGB(0xf49726));
    dot(a,-3,-6,21,RGB(0xffca32));
    for (int i=0;i<24;i++) {
        int half=23+i*i/42;
        int j=scale(i-6,size);
        band(p,a.x,a.y+j,scale(half,size),RGB(0xf49726));
        band(p,a.x-scale(4,size),a.y+j,scale(half-4,size),RGB(0xffca32));
    }
    stroke(a,-14,-3,-11,-13,3,RGB(0xfff0a4));
    stroke(a,-11,-13,-6,-17,3,RGB(0xfff0a4));
    stroke(a,-32,22,32,22,5,RGB(0xffb121));
}

static void duck(icon_t a)
{
    int s=a.size;
    lab_oval(a.p,a.x-scale(3,s),a.y+scale(8,s),scale(50,s),scale(35,s),RGB(0xf29d2e));
    lab_oval(a.p,a.x-scale(6,s),a.y+scale(7,s),scale(48,s),scale(29,s),RGB(0xffda39));
    for (int i=0;i<29;i++)
        band(a.p,a.x+scale(-55+i/3,s),a.y+scale(i-16,s),scale(i/3,s),RGB(0xffda39));
    dot(a,19,-25,31,RGB(0xffda39));
    stroke(a,41,-18,58,-18,5,RGB(0xff8643));
    dot(a,24,-30,6,RGB(0x213656));
    dot(a,26,-32,2,WHITE);
    stroke(a,11,-17,17,-17,4,RGB(0xff9962));
    lab_oval(a.p,a.x-scale(12,s),a.y+scale(12,s),scale(20,s),scale(10,s),RGB(0xffb529));
}

static void stone(icon_t a)
{
    for (int i=-28;i<=28;i++) {
        int width=i<12 ? 43-(12-i)*(12-i)/40 : 43-(i-12)*(i-12)/17;
        int j=a.y+scale(i,a.size);
        band(a.p,a.x,j,scale(width,a.size),RGB(0x4a5677));
        if (i<=8) band(a.p,a.x-1,j,scale(width-2,a.size),RGB(0x8287a1));
    }
    stroke(a,-22,-5,-11,-15,4,RGB(0xb6bed3));
}

static void wood(icon_t a)
{
    int x=a.x-scale(34,a.size),y=a.y-scale(36,a.size);
    box(a.p,x,y,scale(68,a.size),scale(72,a.size),12,RGB(0xa74f23));
    box(a.p,x,y,scale(68,a.size),scale(63,a.size),12,RGB(0xec9d4a));
    int grain=RGB(0xca733e);
    stroke(a,-28,-14,21,-23,3,grain);
    stroke(a,21,-23,27,-21,3,grain);
    stroke(a,-27,18,-18,9,3,grain);
    stroke(a,-18,9,1,6,3,grain);
    stroke(a,1,6,26,9,3,grain);
    stroke(a,-12,18,2,14,3,grain);
    stroke(a,2,14,16,16,3,grain);
}

void lab_item(canvas_t p,int index,int x,int y,int size)
{
    icon_t a={p,x,y,size};
    if (index==0) wood(a);
    else if (index==1) stone(a);
    else duck(a);
}

// The board and every block use the same local coordinates. For angles within
// 12 degrees, the second order rotation differs from sin/cos by < 0.4 px.
typedef struct { canvas_t p; int x,y,s,c; } beam_t;

static int bx(beam_t b,int x,int y) { return b.x+(x*b.c-y*b.s)/1024; }
static int by(beam_t b,int x,int y) { return b.y+(y*b.c+x*b.s)/1024; }

static void bar(beam_t b,int x,int y,int xx,int yy,int r,int color)
{
    line(b.p,bx(b,x,y),by(b,x,y),bx(b,xx,yy),by(b,xx,yy),r*b.c/1024,color);
}

static void brick(beam_t b,int x,int y)
{
    for (int j=-23;j<=23;j++) {
        int n=bx(b,x,j+y);
        int m=by(b,x,j+y);
        // Fill the middle with overlapping rows and round out the corners.
        int h=23*b.c/1024;
        for (int k=-h;k<=h;k++) {
            int u=n+k,v=m+k*b.s/b.c;
            if ((unsigned)u<480 && (unsigned)v<480) b.p[v*480+u]=RGB(0xff7868);
        }
    }
    int red=RGB(0xdc4359),pink=RGB(0xff7868);
    bar(b,x-23,y+23,x+23,y+23,13,red);
    bar(b,x-23,y-23,x+23,y-23,13,pink);
    bar(b,x-23,y-23,x-23,y+14,13,pink);
    bar(b,x+23,y-23,x+23,y+14,13,pink);
    bar(b,x-23,y+14,x+23,y+14,13,pink);
    bar(b,x-25,y-15,x-23,y-23,3,RGB(0xffcf9a));
    bar(b,x-23,y-23,x-16,y-25,3,RGB(0xffcf9a));
    bar(b,x,y,x,y,8,RGB(0xfff9d8));
}

static void slot(beam_t b,int x,int y)
{
    for (int d=-1;d<=1;d+=2) {
        for (int j=-29;j<=21;j+=16) {
            bar(b,x+j,y+35*d,x+j+7,y+35*d,3,RGB(0xe76350));
            bar(b,x+35*d,y+j,x+35*d,y+j+7,3,RGB(0xe76350));
        }
    }
}

void lab_beam(canvas_t p,const lab_t *g,bool small)
{
    int s=(int)(g->angle*17.872f),c=1024-s*s/2048;
    int size=small ? 45 : 100;
    beam_t b={p,small ? 127 : 240,small ? 393 : 244,scale(s,size),scale(c,size)};
    int h=small ? 49 : 100;
    for (int i=0;i<h;i++) band(p,b.x,b.y+i,(i+2)*3/4,RGB(0xeb8057));
    bar(b,-190,0,190,0,17,RGB(0x106c75));
    bar(b,-195,-6,195,-6,11,RGB(0x18aea4));
    if (!small && g->level>=2) {
        for (int i=64;i<=160;i+=32) {
            disk(p,bx(b,i,0),by(b,i,0),4,CREAM);
            disk(p,bx(b,-i,0),by(b,-i,0),4,CREAM);
        }
    }
    for (int i=0;i<2;i++) {
        int x=i ? g->arm[i] : -g->arm[i];
        int n=g->blocks[i];
        beam_t block=b;
        if (!small) {
            // A double stack stays below the two navigation buttons.
            block.c=block.c*5/6;
            block.s=block.s*5/6;
            x=x*6/5;
        }
        int desired=g->blocks[1-i]*g->arm[1-i];
        if (g->level>=2 && !g->family.enabled && n>0 && desired%n==0) {
            int aim=desired/n;
            if (aim!=g->arm[i] && aim<=160 && aim>=64 && !(aim%32))
                slot(block,(i ? aim : -aim)*6/5,-55);
        }
        for (int j=0;j<n;j++) brick(block,x,-55-72*j);
        // A shorter arm can already balance two blocks against one.
        if (!small && g->level<=1 && n<2 && n*g->arm[i]<desired) slot(block,x,-55-72*n);
    }
    disk(p,b.x,b.y,small ? 8 : 16,WHITE);
    if (!small) disk(p,b.x,b.y,7,RGB(0xfac038));
}

void lab_torch(canvas_t p,int x,int y,int size)
{
    icon_t a={p,x,y,size};
    stroke(a,-43,0,10,0,20,RGB(0xe96646));
    stroke(a,-48,-6,13,-6,14,RGB(0xff9162));
    stroke(a,-33,-7,-21,-7,5,RGB(0xfff2c4));
    for (int i=7;i<=48;i++) {
        int h=scale(18+i/2,size);
        box(p,x+scale(i,size),y-h,1,2*h,0,RGB(0x0a917f));
    }
    stroke(a,50,-34,50,34,8,RGB(0x33d1b5));
    stroke(a,57,-29,57,29,4,WHITE);
}

void lab_bunny(canvas_t p,int x,int y,int height,int color)
{
    int s=height*100/150;
    icon_t a={p,x,y,s};
    for (int d=-1;d<=1;d+=2) {
        stroke(a,25*d,-64,14*d,-22,11,color);
        lab_oval(p,x+scale(23*d,s),y+scale(66,s),scale(16,s),scale(9,s),color);
    }
    lab_oval(p,x,y+scale(48,s),scale(30,s),scale(26,s),color);
    box(p,x-scale(39,s),y-scale(30,s),scale(78,s),scale(66,s),scale(31,s),color);
    if (color!=RGB(0xfff7ec)) return;
    for (int d=-1;d<=1;d+=2) {
        stroke(a,23*d,-57,18*d,-39,4,RGB(0xff97ae));
        stroke(a,15*d,-1,15*d,3,3,RGB(0x5b3864));
        stroke(a,6*d,14,0,18,3,RGB(0x5b3864));
        stroke(a,23*d,12,27*d,12,4,RGB(0xffacc2));
    }
}
