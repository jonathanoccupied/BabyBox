// SPDX-License-Identifier: Apache-2.0
#include "lab/levels.h"
#include "lab/world.h"
#include "reading/drawing.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static uint16_t frame[480*480];
bool lab_say(lab_cue_t cue) { return cue<LAB_CUE_COUNT; }

const uint8_t *port_pictures(size_t *size)
{
    *size=0;
    return NULL;
}

static int count(int x,int y,int w,int h,int color)
{
    int n=0;
    for (int j=y;j<y+h;j++) for (int i=x;i<x+w;i++) n+=frame[j*480+i]==color;
    return n;
}

static void draw(lab_t g,const char *name)
{
    lab_draw(&g,frame);
    assert(count(30,29,56,54,WHITE)>1800);
    if (!g.sound_error) assert(count(395,29,54,54,RGB(0x10b69e))>1200);
    if (g.page!=LAB_MENU) {
        assert(count(114,371,81,78,RGB(0xffbf26))>2200);
        assert(count(285,371,81,78,RGB(0x10b69e))>2200);
        assert(count(130,22,210,63,WHITE)>4100);
    }
    if (!getenv("LAB_CAPTURE") || !name) return;
    char path[120];
    int n=snprintf(path,sizeof path,"build-tests/lab-%s.rgb565",name);
    assert(n>0 && n<(int)sizeof path);
    FILE *dest=fopen(path,"wb");
    assert(dest && fwrite(frame,1,sizeof frame,dest)==sizeof frame && !fclose(dest));
}

static void ball(void)
{
    lab_t g={.level=1,.page=LAB_BALL,.x=91,.y=155,.high=true};
    draw(g,"start");
    assert(count(51,115,80,80,RGB(0xff675f))>2900);
    assert(count(84,33,305,45,RGB(0xffbf26))==0);
    g.x=316;
    g.y=lab_track_y(g.x);
    g.peak_x=g.x;
    g.peak_y=g.y;
    g.high=false;
    g.cue=LAB_HIGHER;
    g.attempts=1;
    draw(g,"retry");
    assert(count(275,279,81,81,RGB(0xff675f))>2800);
    assert(count(108,165,60,74,RGB(0x168d87))>200);
    g.rang=true;
    g.active=true;
    g.x=379;
    g.y=lab_track_y(g.x);
    draw(g,"ding");
    assert(count(310,118,110,96,RGB(0xff9454))>100);
}

static void water(void)
{
    lab_t g={.level=1,.tray={0,2,1},.page=LAB_WATER};
    draw(g,"tray");
    assert(count(50,255,100,70,RGB(0xffda39))==0);
    g.water_y[0]=261;
    g.water_y[1]=416;
    g.water_y[2]=251;
    g.splash[2]=275;
    draw(g,"pond");
    assert(count(190,202,100,92,RGB(0xffda39))>1900);
    assert(count(327,385,100,60,RGB(0x4a5677))>500);
    for (int i=1;i<=3;i++) {
        g.drag=i;
        g.last_x=i%2 ? 478 : 2;
        g.last_y=479;
        draw(g,NULL);
    }
}

static void balance(void)
{
    lab_t g={.level=1,.page=LAB_BALANCE,.arm={128,128},.blocks={2,1},.angle=-7};
    draw(g,"tilt");
    assert(count(36,91,160,180,RGB(0xff7868))>4800);
    assert(count(274,84,181,155,RGB(0xff7868))>2200);
    g.cue=LAB_LEVEL;
    g.angle=0;
    g.arm[0]=64;
    draw(g,"lever");
    assert(count(285,90,166,91,RGB(0xe76350))==0);
    g.arm[0]=128;
    g.blocks[1]=2;
    draw(g,"balanced");
    assert(count(36,91,160,142,RGB(0xff7868))==count(284,91,160,142,RGB(0xff7868)));
    g.arm[1]=160;
    g.angle=10.7f;
    g.blocks[0]=0;
    draw(g,NULL);
}

static void shadow(void)
{
    lab_t g={.level=1,.target_height=194,.page=LAB_SHADOW,.rabbit_x=155,.shadow_height=310};
    draw(g,"large");
    int projected=count(304,56,170,366,RGB(0x594678));
    assert(projected>17000);
    assert(!count(300,374,166,46,RGB(0x594678))); // projection stays above buttons
    g.rabbit_x=304;
    g.shadow_height=145;
    draw(g,"small");
    int small=count(304,56,170,366,RGB(0x594678));
    assert(small>3600 && small*3<projected);
}

static void adventures(void)
{
    lab_t g={.page=LAB_BALL,.level=2,.star_count=1,.star_x={220,285},.x=91};
    g.y=lab_path_y(&g,g.x);
    draw(g,"hills");
    assert(count(195,215,51,75,RGB(0xffdc4c))>220);
    g.level=3;
    g.star_count=2;
    g.stars=1;
    draw(g,"stars");
    assert(count(260,130,51,78,RGB(0xffdc4c))>220);
    g=(lab_t){.page=LAB_WATER,.level=3,.tray={1,0,2},.target_item=0,.cargo={2},
        .tilt=80,.water_y={408,416,251}};
    draw(g,"loaded");
    assert(count(210,306,70,85,RGB(0xff7868))>410);
    g=(lab_t){.page=LAB_BALANCE,.level=3,.arm={128,128},.blocks={2,1},.angle=-7};
    draw(g,"lever3");
    assert(count(135,132,87,91,RGB(0xe76350))>60);
    g=(lab_t){.page=LAB_SHADOW,.level=3,.rabbit_x=272,.shadow_height=164,.target_height=270};
    draw(g,"target");
    assert(count(287,86,182,321,RGB(0xf48348))>300);
    g.solved=true;
    g.shadow_height=g.target_height;
    draw(g,"match");
}

static void expedition(void)
{
    lab_t g={0};
    for (lab_page_t w=LAB_BALL;w<=LAB_ENGINEER;w++) {
        g.completed[w]=7;
        for (int i=1;i<=lab_limit(w);i++) {
            lab_level(&g,w,i,0);
            lab_draw(&g,frame);
            g.picker=true; g.sheet=(i-1)/15;
            lab_draw(&g,frame);
            assert(count(195,104,268,360,WHITE)>12000);
            g.picker=false; g.hint=true;
            lab_draw(&g,frame);
            assert(count(36,134,408,184,WHITE)>40000);
        }
    }
    lab_level(&g,LAB_MENU,0,0);
    lab_draw(&g,frame);
    assert(count(108,15,120,80,RGB(0xffdb8b))>2000);
}

static void family(void)
{
    lab_t g={.family={.enabled=true},.page=LAB_BALL,.level=1,.x=91,.y=155};
    lab_draw(&g,frame);
    assert(count(51,115,80,80,RGB(0xff675f))>2900);
    assert(count(186,119,110,100,RGB(0xffb865))>3500);
    assert(count(25,122,10,10,RGB(0xcbf2ff))==100);
    g.family=(family_t){.enabled=true,.alternate=true,.last_start=91,.last_peak=374};
    g.held=true; g.drag=1; g.x=158; g.y=282;
    lab_draw(&g,frame);
    assert(count(25,122,10,10,RGB(0x6463a4))==100);
    assert(count(76,140,30,30,RGB(0xffb2a2))>180);
    assert(count(360,250,30,30,RGB(0x20a49c))>100);
    assert(count(113,237,90,90,WHITE)>900);
    g.family=(family_t){.enabled=true,.handed=true,.card=91,.prompt=true};
    g.held=false; g.drag=0; g.solved=true; g.rang=true;
    lab_draw(&g,frame);
    assert(count(216,399,112,64,WHITE)>5200);
    assert(count(144,399,64,64,WHITE)>2200);
    assert(count(395,30,55,55,RGB(0x0c9689))>1000);
    assert(!count(360,250,30,30,RGB(0x20a49c)));
    for (int page=LAB_WATER;page<=LAB_ENGINEER;page++) {
        for (int i=0;i<2;i++) {
            g=(lab_t){.page=page,.level=page==LAB_ENGINEER ? 7 : page==LAB_WATER ? 4 : 1,
                      .family={.enabled=true,.alternate=i},.arm={128,128},.blocks={1,1},
                      .target_height=200,.rabbit_x=210,.shadow_height=180};
            if (page==LAB_WATER) water_init(&g);
            if (page==LAB_ENGINEER) engineer_init(&g);
            lab_draw(&g,frame);
            assert(count(160,399,160,64,WHITE)>7800);
            g.solved=true;
            lab_draw(&g,frame);
            assert(count(120,20,55,60,GREEN)>400);
        }
    }
    lab_story(frame);
    assert(count(30,29,56,54,WHITE)>1800);
    assert(count(150,397,180,64,WHITE)>10000);
}

int main(void)
{
    family();
    expedition();
    draw((lab_t){.page=LAB_MENU},"menu");
    assert(count(21,114,210,166,RGB(0xabe3ff))>13000);
    assert(count(248,114,210,166,RGB(0xb1f3dd))>13000);
    assert(count(21,295,210,166,RGB(0xffeb9c))>13000);
    assert(count(248,295,210,166,RGB(0x9f96e8))>13000);
    draw((lab_t){.page=LAB_MENU,.sound_error=true},NULL);
    assert(!count(395,29,54,54,RGB(0x10b69e)));
    ball();
    water();
    balance();
    shadow();
    adventures();
    puts("Lab menu, moving ball, ding, floating, sinking, tilt, shadows and clipped drag PASS");
}
