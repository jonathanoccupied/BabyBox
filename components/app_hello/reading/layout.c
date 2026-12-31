// SPDX-License-Identifier: Apache-2.0
#include "drawing.h"

static void star(canvas_t p,int x,int y,int size,int color)
{
    const int points[]={0,-20,19,-6,12,16,-12,16,-19,-6};
    disk(p,x,y,10*size/20,color);
    for (int i=0;i<10;i+=2)
        for (int j=0;j<13;j++)
            disk(p,x+points[i]*j*size/280,y+points[i+1]*j*size/280,(14-j)*size/34+1,color);
}

static void speaker(canvas_t p,int x,int y,int color)
{
    box(p,x-22,y-8,14,17,3,color);
    for (int i=0;i<12;i++) line(p,x-13+i,y-6-i,x-13+i,y+6+i,2,color);
    for (int j=0;j<2;j++) {
        int r=8+9*j;
        for (int i=-r;i<=r;i++) disk(p,x+5+r-i*i/(2*r),y+i,2,color);
    }
}

static void header(const lesson_t *g,canvas_t p)
{
    disk(p,57,60,37,GUIDE);
    disk(p,57,56,37,WHITE);
    line(p,39,56,74,56,4,INK);
    line(p,39,56,53,42,4,INK);
    line(p,39,56,53,70,4,INK);
    int earned=(int)g->index+(g->phase>=REWARD);
    for (int i=0;i<3;i++) star(p,192+48*i,45,20,i<earned ? SUN : RGB(0xdedacf));
    disk(p,422,60,37,GREEN);
    disk(p,422,56,37,g->sound_error ? STONE : MINT);
    speaker(p,422,56,WHITE);
}

static void forward(canvas_t p)
{
    disk(p,413,413,41,GOLD);
    disk(p,413,407,41,SUN);
    for (int i=0;i<29;i++) {
        int d=17-i*3/5;
        line(p,403+i,407-d,403+i,407+d,3,WHITE);
    }
}

static void example(const lesson_t *g,canvas_t p)
{
    const card_t *item=lesson_card(g);
    if (g->phase!=LEARN && lesson_rows(g)) {
        disk(p,240,148,52,MINT);
        speaker(p,240,148,WHITE);
        return;
    }
    if (!picture(p,item->word,240,177)) {
        // For abstract concepts, offer an oversized voice target, with no
        // unrelated object that could teach the wrong meaning.
        disk(p,240,176,63,RGB(0xc3f5df));
        disk(p,240,176,49,MINT);
        speaker(p,240,176,WHITE);
        star(p,145,156,16,SUN);
        star(p,334,199,13,CORAL);
    }
    if (g->phase==LEARN) {
        letter(p,item,235,361,item->length>1 ? 264 : 204,65535,INK);
        forward(p);
    }
}

static void choices(const lesson_t *g,canvas_t p)
{
    for (int i=0;i<2;i++) {
        bool target=(bool)i==g->right;
        bool dim=!target && (g->hint || g->phase==REWARD);
        bool highlight=target && g->phase==REWARD;
        const card_t *item=target ? lesson_card(g) : &g->cards[g->distractor];
        bool rows=lesson_rows(g);
        int x=rows ? 14 : 14+i*233,y=rows ? 220+129*i : 278;
        int width=rows ? 452 : 219,height=rows ? 115 : 186;
        int size=rows ? (int)item->length*90 : item->length==1 ? 164 : 192;
        box(p,x,y,width,height,33,highlight ? GREEN : dim ? GUIDE : RGB(0xffd778));
        box(p,x+3,y+3,width-6,height-12,31,highlight ? SOFT : dim ? RGB(0xf2efe7) : WHITE);
        letter(p,item,x+width/2,y+height/2-2,size,65535,dim ? STONE : INK);
        if (highlight) {
            int cx=x+width-31,cy=y+29;
            disk(p,cx,cy,19,GREEN);
            line(p,cx-10,cy,cx-3,cy+7,3,WHITE);
            line(p,cx-3,cy+7,cx+9,cy-6,3,WHITE);
        }
    }
}

static void writing(const lesson_t *g,canvas_t p)
{
    const card_t *card=lesson_card(g);
    int w=card->length>1 ? 428 : 302;
    box(p,17,103,446,276,44,WHITE);
    letter(p,card,240,247,w,65535,RGB(0xe7ecee));
    letter(p,card,240,247,w,lesson_progress(g),INK);
    if (g->phase==READY) {
        star(p,79,132,18,SUN);
        star(p,398,159,13,CORAL);
        forward(p);
    }
}

static void collection(const lesson_t *g,canvas_t p)
{
    for (int i=0;i<3;i++) {
        const card_t *card=&g->cards[(g->offset+i)%g->count];
        int x=80+i*160;
        box(p,x-68,138,136,183,26,RGB(0xffde8c));
        box(p,x-68,138,136,177,26,WHITE);
        star(p,x,140,27,SUN);
        letter(p,card,x,231,127,65535,INK);
    }
    forward(p);
}

void lesson_draw(const lesson_t *g,uint16_t *pixels,unsigned now)
{
    (void)now;
    for (int i=0;i<480*480;i++) pixels[i]=CREAM;
    header(g,pixels);
    if (g->phase==COLLECT) collection(g,pixels);
    else if (g->phase==WRITE || g->phase==READY) writing(g,pixels);
    else {
        example(g,pixels);
        if (g->phase!=LEARN) choices(g,pixels);
    }
    if (g->unsaved) disk(pixels,240,83,5,CORAL);
}
