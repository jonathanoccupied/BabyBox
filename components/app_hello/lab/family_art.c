// SPDX-License-Identifier: Apache-2.0
#include "family.h"
#include "art.h"
#include <stdlib.h>

static void paw(canvas_t p,int x,int y,int d,int color)
{
    disk(p,x,y,9,color);
    for (int i=-1;i<=1;i++) disk(p,x+i*7,y-13+abs(i)*2,3,color);
    disk(p,x+12*d,y-3,3,color);
}

// Keep the eyes on the ball. The sleeping bear wakes up if it hears a
// collision, but the moon in the goal remains until the next challenge.
static void cub(canvas_t p,const lab_t *g)
{
    int x=240,y=FAMILY_BEAR_Y;
    bool asleep=g->family.alternate && !g->rang;
    int fur=RGB(0xd88346),dark=RGB(0x6e3328),light=RGB(0xffb865);
    int look=((int)g->x-240)/38;
    for (int d=-1;d<=1;d+=2) {
        int ear=y-32-(g->rang && g->active ? 5 : 0);
        disk(p,x+40*d,ear,21,fur);
        disk(p,x+40*d,ear,12,dark);
    }
    lab_oval(p,x,y+6,57,50,fur);
    lab_oval(p,x,y,55,48,light);
    for (int d=-1;d<=1;d+=2) {
        int a=x+21*d;
        if (asleep || g->solved) {
            int bend=asleep ? 4 : -4;
            line(p,a-6,y-3,a,y-3+bend,2,dark);
            line(p,a+6,y-3,a,y-3+bend,2,dark);
        } else {
            disk(p,a+look,y-3,7,dark);
            disk(p,a+look+2,y-6,2,WHITE);
        }
        lab_oval(p,x+36*d,y+8,7,4,CORAL);
    }
    lab_oval(p,x,y+17,23,17,CREAM);
    lab_oval(p,x,y+9,8,6,dark);
    line(p,x,y+13,x,y+23,1,dark);
    for (int d=-1;d<=1;d+=2) line(p,x,y+23,x+8*d,y+20,1,dark);
    if (g->solved) {
        lab_star(p,169,147,18);
        lab_star(p,310,203,23);
    }
}

void family_scene(const lab_t *g,canvas_t p)
{
    const family_t *f=&g->family;
    cub(p,g);
    if (f->last_peak) {
        int x=f->last_start;
        disk(p,x,(int)lab_track_y(x),12,WHITE);
        disk(p,x,(int)lab_track_y(x),8,RGB(0xffb2a2));
        for (int j=242;j<f->last_peak-10;j+=19) disk(p,j,(int)lab_track_y(j),4,WHITE);
        disk(p,f->last_peak,(int)lab_track_y(f->last_peak),10,WHITE);
        disk(p,f->last_peak,(int)lab_track_y(f->last_peak),6,RGB(0x20a49c));
    }
    if (g->held && g->drag && !g->active) disk(p,(int)g->x,(int)g->y,44,WHITE);
}

void family_controls(const lab_t *g,canvas_t p)
{
    const family_t *f=&g->family;
    if (g->solved && g->page!=LAB_BALL) {
        disk(p,148,54,20,GREEN);
        line(p,138,53,146,61,3,WHITE);
        line(p,146,61,159,46,3,WHITE);
    } else if (g->page==LAB_WATER) lab_item(p,2,149,56,42);
    else if (g->page==LAB_BALANCE) {
        int dir=f->alternate ? 1 : -1;
        line(p,149,36,149,70,4,MINT);
        for (int d=-1;d<=1;d+=2) line(p,149,53+dir*17,149+13*d,53+dir*4,4,MINT);
    } else if (g->page==LAB_SHADOW) lab_bunny(p,149,54,f->alternate ? 32 : 56,RGB(0x554c8d));
    else if (g->page==LAB_ENGINEER) {
        box(p,127,38,45,32,7,CORAL);
        line(p,131,43,149,54,2,WHITE);
        line(p,167,43,149,54,2,WHITE);
    } else if (f->alternate) {
        disk(p,149,54,22,RGB(0xffc120));
        disk(p,158,47,20,WHITE);
        disk(p,162,49,4,SUN);
    } else lab_bell(p,150,53,61,0);
    if (f->prompt) {
        disk(p,422,56,36,RGB(0x0c9689));
        disk(p,422,61,15,WHITE);
        line(p,415,37,415,63,5,WHITE);
        line(p,403,57,412,66,4,WHITE);
        line(p,425,50,425,63,4,WHITE);
        line(p,433,53,433,63,4,WHITE);
        disk(p,415,28,3,SUN);
    }
    paw(p,FAMILY_PASS-13,FAMILY_ROW+5,-1,WHITE);
    paw(p,FAMILY_PASS+13,FAMILY_ROW+5,1,WHITE);
    bool replay=family_replay(g);
    box(p,replay ? 144 : 160,399,replay ? 64 : 160,64,28,WHITE);
    int left=replay ? 162 : 188;
    for (int i=0;i<4;i++)
        box(p,left+i%2*17,416+i/2*17,13,13,4,i==0 ? CORAL : MINT);
    if (replay) {
        box(p,216,399,112,64,28,WHITE);
        for (int i=0;i<18;i++) line(p,236+i,420+i*2/3,236+i,442-i*2/3,1,MINT);
    }
    if (g->page!=LAB_BALL) {
        box(p,48,444,68,28,14,WHITE);
        box(p,358,444,80,28,14,WHITE);
    }
}
