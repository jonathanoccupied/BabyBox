// SPDX-License-Identifier: Apache-2.0
#include "reading/drawing.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void story_art(uint16_t *pixels,unsigned stage,unsigned path,unsigned frame,int pressed);
enum { WIDTH=480, SIZE=WIDTH*WIDTH };
static uint16_t guarded[SIZE+2], before[SIZE];
static uint16_t *const image=guarded+1;

// Resolve the unrelated reading sprite provider in ink.c on every host.
const uint8_t *port_pictures(size_t *length)
{
    *length=0;
    return NULL;
}

static void render(unsigned stage,unsigned path,unsigned frame,int pressed)
{
    guarded[0]=guarded[SIZE+1]=0xcafe;
    story_art(image,stage,path,frame,pressed);
    assert(guarded[0]==0xcafe && guarded[SIZE+1]==0xcafe);
}

static unsigned changes(int x,int y,int w,int h)
{
    unsigned count=0;
    for (int row=y;row<y+h;row++) for (int i=x;i<x+w;i++)
        count+=before[WIDTH*row+i]!=image[WIDTH*row+i];
    return count;
}

static void cards(unsigned stage,unsigned path)
{
    render(stage,path,0,-1);
    memcpy(before,image,sizeof(before));
    for (int i=0;i<2;i++) {
        int x=i ? 353:127;
        unsigned icon=0;
        for (int y=346;y<455;y++) for (int j=x-75;j<x+75;j++) {
            if (y>=421) assert(before[WIDTH*y+j]==CREAM);
            else icon+=before[WIDTH*y+j]!=CREAM;
        }
        assert(icon>1000);
        render(stage,path,0,i);
        assert(changes(x-100,334,200,128)>900);
        assert(changes(WIDTH-x-100,334,200,128)==0);
        assert(changes(0,0,WIDTH,330)==0);
    }
}

static void dump(unsigned stage,unsigned path)
{
    char name[40];
    snprintf(name,sizeof(name),"scene-%u-%u.ppm",stage,path);
    FILE *f=fopen(name,"wb");
    assert(f);
    fprintf(f,"P6\n480 480\n255\n");
    for (int i=0;i<SIZE;i++) {
        unsigned c=image[i];
        fputc((c>>11)*255/31,f);
        fputc(((c>>5)&63)*255/63,f);
        fputc((c&31)*255/31,f);
    }
    assert(fclose(f)==0);
}

static unsigned duck_pixels(int x,int y,int w,int h)
{
    unsigned count=0;
    for (int row=y;row<y+h;row++)
        for (int i=x;i<x+w;i++) count+=image[row*WIDTH+i]==RGB(0xffd54f);
    return count;
}

int main(int argc,char **argv)
{
    // A lost duck should still be in the water. Both endings bring it home.
    for (unsigned stage=1;stage<4;stage++) {
        render(stage,1,22,-1);
        assert(duck_pixels(305,210,118,60)>850);
        assert(duck_pixels(342,111,110,73)<100);
    }
    for (unsigned path=1;path<16;path+=8) {
        render(4,path,25,-1);
        assert(duck_pixels(342,111,110,73)>1200);
        assert(duck_pixels(305,210,118,60)<100);
    }
    for (unsigned stage=0;stage<=4;stage++) for (unsigned path=0;path<(1u<<stage);path++) {
        cards(stage,path);
        memset(image,0,SIZE*sizeof(*image));
        render(stage,path,0,-1);
        assert(!memcmp(image,before,sizeof(before)));
        render(stage,path,7,-1);
        assert(changes(0,78,WIDTH,200)>300);
        render(stage,path,22,-1);
        if (argc==2 && !strcmp(argv[1],"dump")) dump(stage,path);
        memcpy(before,image,sizeof(before));
        if (stage) {
            render(stage,path^(1u<<(stage-1)),22,-1);
            assert(changes(0,78,WIDTH,200)>1000);
        }
        for (unsigned frame=0;frame<32;frame++) render(stage,path,frame,-1);
        render(stage,path,UINT_MAX,-1);
    }
    // The duck follows the reflected star. The lighthouse route instead
    // leaves a broad trail of light for the boat.
    render(4,8,22,-1);
    memcpy(before,image,sizeof(before));
    render(4,9,22,-1);
    assert(changes(269,225,55,48)>400);
    puts("Story art · 31 scenes, reserved captions, animation and choice highlights PASS");
}
