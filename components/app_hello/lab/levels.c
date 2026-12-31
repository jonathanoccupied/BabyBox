// SPDX-License-Identifier: Apache-2.0
#include "levels.h"
#include "physics.h"
#include "world.h"
#include <stdlib.h>
#include <string.h>

#define EXPERIMENT(w) {w##_init,w##_touch,w##_step,w##_draw}
const experiment_t experiments[6]={
    {0},EXPERIMENT(ball),EXPERIMENT(water),EXPERIMENT(force),EXPERIMENT(light),EXPERIMENT(engineer)
};

enum { VARIANTS=6, TILT_DEADBAND=12, LEAN=48 };

static void ramp(lab_t *s)
{
    static const int starts[]={91,158,108,145,98,133};
    lab_set_ball(s,starts[s->variant]);
    s->star_count=s->level-1;
    s->star_x[0]=220+3*(int)(s->variant%3);
    s->star_x[1]=285+5*(int)(s->variant%3);
}

static void pond(lab_t *s)
{
    static const int tray[][3]={{0,2,1},{2,1,0},{1,0,2},{0,1,2},{1,2,0},{2,0,1}};
    unsigned row=(s->variant+s->level-1)%VARIANTS;
    memcpy(s->tray,tray[row],sizeof s->tray);
    s->target_item=(s->variant+s->level)%2 ? 0 : 2;
}

static void lever(lab_t *s)
{
    int side=(int)(s->variant%2);
    s->moving_side=side;
    s->blocks[side]=s->level==2 ? 1 : 2;
    s->blocks[1-side]=1;
    s->arm[0]=s->arm[1]=128;
    if (s->level==2) {
        s->arm[side]=64;
        if (s->variant>1) s->arm[1-side]=160;
    } else if (s->level==3 && s->variant>1) {
        s->arm[side]=s->variant>3 ? 96 : 160;
    }
    s->angle=(s->blocks[1]*s->arm[1]-s->blocks[0]*s->arm[0])*(7.f/128);
}

static void puppet(lab_t *s)
{
    static const int targets[][VARIANTS]={
        {155,304,155,304,155,304}, {188,264,180,255,204,272}, {225,193,240,218,264,178}
    };
    int target=targets[s->level-1][s->variant];
    lab_project(s,target);
    s->target_height=s->shadow_height;
    int x=target<215 ? 270 : 155;
    if (s->level==1) x=target==155 ? 196 : 222;
    lab_project(s,x);
}

void lab_match(lab_t *s)
{
    static const int margin[]={0,22,13,7};
    s->solved=abs(s->target_height-s->shadow_height)<=margin[s->level];
}

void lab_level(lab_t *s,lab_page_t page,int level,unsigned now)
{
    unsigned variant=s->variant;
    if (s->page!=page && page!=LAB_MENU) {
        variant=s->next_variant[page];
        s->next_variant[page]=(variant+1)%VARIANTS;
    }
    bool journey=s->journey;
    uint32_t completed[6];
    memcpy(completed,s->completed,sizeof completed);
    unsigned sequence[6];
    memcpy(sequence,s->next_variant,sizeof sequence);
    memset(s,0,sizeof *s);
    memcpy(s->next_variant,sequence,sizeof sequence);
    memcpy(s->completed,completed,sizeof completed);
    s->journey=journey && page!=LAB_MENU;
    s->variant=variant;
    s->page=page;
    s->level=level;
    s->last_ms=now;
    if (advanced(s)) {
        s->active=true;
        experiments[page].init(s);
        return;
    }
    if (page==LAB_BALL) ramp(s);
    if (page==LAB_WATER) pond(s);
    if (page==LAB_BALANCE) lever(s);
    if (page==LAB_SHADOW) puppet(s);
}

void lab_prepare(lab_t *s,unsigned seed)
{
    memset(s,0,sizeof *s);
    for (int i=0;i<6;i++) s->next_variant[i]=seed%VARIANTS;
}

void lab_welcome(lab_t *s,unsigned now)
{
    // Entering from Home must keep the visit sequence of each world.
    lab_level(s,LAB_MENU,0,now);
    s->cue=LAB_WELCOME;
    s->sound_error=!lab_say(s->cue);
}

void lab_open_seed(lab_t *s,unsigned now,unsigned seed)
{
    lab_prepare(s,seed);
    lab_welcome(s,now);
}

void lab_motion(lab_t *s,int tilt)
{
    if (s->page==LAB_MENU || s->family.enabled) return;
    int t=tilt<-100 ? -100 : tilt>100 ? 100 : tilt;
    if (abs(t)<=TILT_DEADBAND) t=0;
    if (advanced(s)) { s->world.roll=t; return; }
    if (!t) s->motion_latch=false;
    if (s->tilt==t) return;
    s->tilt=t;
    if (s->held) return;
    if (s->page==LAB_WATER) s->active=true;
    if (s->page==LAB_SHADOW && t) s->active=true;
    if (s->page==LAB_BALL && !s->rang && t && (s->attempts || t>LEAN)) {
        s->attempts+=!s->attempts;
        s->active=true;
    }
    if (s->page==LAB_BALANCE && abs(t)>LEAN && !s->motion_latch) {
        int side=s->moving_side;
        int sign=(t>0)==side ? 1 : -1;
        int arm=s->arm[side]+LAB_ARM_STEP*sign;
        s->motion_latch=true;
        if (arm<LAB_MIN_ARM || arm>LAB_MAX_ARM) return;
        s->arm[side]=arm;
        s->active=true;
        ++s->attempts;
    }
}
