// SPDX-License-Identifier: Apache-2.0
#include "family.h"
#include "levels.h"
#include "physics.h"
#include "world.h"
#include <stdlib.h>

// A version, room and goal select a fixed, tested layout. Only the slope
// also stores a completed demonstration. Replay always runs the solver.
enum { CARD_V1=0x01000000, ALTERNATE=256, ROOM=512, LAST_START=211, SLOP=18 };

static void setup(lab_t *g,lab_page_t page,bool alternate,unsigned now)
{
    // The menu reset preserves every original challenge's visit counter.
    lab_level(g,LAB_MENU,0,now);
    g->family=(family_t){.enabled=true,.alternate=alternate};
    g->variant=0;
    g->page=page;
    g->level=1;
    switch (page) {
    case LAB_BALL: lab_set_ball(g,LAB_START); break;
    case LAB_WATER:
        g->level=4;
        water_init(g);
        break;
    case LAB_BALANCE:
        g->level=2;
        g->blocks[0]=g->blocks[1]=1;
        g->arm[0]=g->arm[1]=128;
        break;
    case LAB_SHADOW:
        lab_project(g,alternate ? 304 : 155);
        g->target_height=g->shadow_height;
        lab_project(g,226);
        break;
    case LAB_ENGINEER:
        g->level=7;
        g->variant=alternate;
        engineer_init(g);
        break;
    case LAB_MENU: break;
    }
}

void lab_family(lab_t *g,unsigned now,uint32_t card)
{
    unsigned page=LAB_BALL+((card/ROOM)&7);
    int start=card&255;
    bool invalid=card && ((card&~4095u)!=CARD_V1 || page>LAB_ENGINEER ||
                 (start && (page!=LAB_BALL || start<LAB_START || start>LAST_START)));
    if (invalid) {
        setup(g,LAB_BALL,false,now);
        g->family.incompatible=true;
        return;
    }
    setup(g,page,(card&ALTERNATE)!=0,now);
    g->family.card=card;
    g->family.handed=card!=0;
}

void family_step(lab_t *g)
{
    family_t *f=&g->family;
    if (g->page==LAB_BALANCE) {
        lab_step(g);
        g->solved=!g->active && !g->held &&
            (f->alternate ? g->arm[1]>g->arm[0] : g->arm[1]<g->arm[0]);
        return;
    }
    if (lab_step(g)==LAB_DING) g->sound_error=!lab_chime();
    // A collision is audible at impact. A result is valid only after
    // returning to rest. An interrupted attempt never replaces the last one.
    g->solved=false;
    if (!g->active && g->peak_x>LAB_PIVOT) {
        g->solved=g->rang!=f->alternate;
        f->last_start=f->start;
        f->last_peak=(int)g->peak_x;
        f->idle=0;
    }
}

static void release(lab_t *g,int start,unsigned now)
{
    lab_set_ball(g,start);
    g->family.start=start;
    g->active=true;
    g->solved=false;
    g->last_ms=now;
    g->remainder=0;
}

static int placement(int x,int y)
{
    // Two connected projections let a vertical drag cover the steep part,
    // while following the shallow section toward the valley still works.
    if (x>=LAB_START && x<=LAST_START && abs(y-(int)lab_track_y(x))<8) return x;
    if (x>=LAB_LOW && y>=282) return x>LAST_START ? LAST_START : x;
    int delta=((x-LAB_START)*67+(y-155)*127)*67/(67*67+127*127);
    return delta<0 ? LAB_START : delta>67 ? LAB_LOW : LAB_START+delta;
}

enum { NONE, BALL, GOAL, HELP, RETRY, PASS, REPLAY, NEXT_TOY, PLAY_AREA };

static int target(const lab_t *g,int x,int y)
{
    if (x>=374 && y<=103) return HELP;
    if (x>=111 && x<=369 && y<=99) return GOAL;
    if (y>=365 && abs(x-FAMILY_RETRY)<=50) return RETRY;
    if (y>=365 && abs(x-FAMILY_PASS)<=50) return PASS;
    if (x>=136 && x<=344 && y>=393) {
        if (family_replay(g) && x>=216) return REPLAY;
        return NEXT_TOY;
    }
    if (g->page!=LAB_BALL) {
        if (y<102 || y>362 || (g->page==LAB_BALANCE && x<=250)) return NONE;
        return PLAY_AREA;
    }
    if (abs(x-240)<=61 && abs(y-FAMILY_BEAR_Y)<=59) return GOAL;
    if (abs(x-(int)g->x)<=45 && abs(y-(int)g->y)<=45) return BALL;
    if (x>=43 && x<=225 && y>=106 && y<=359 && abs(y-(int)lab_track_y(x))<=63) return BALL;
    return NONE;
}

static bool help(lab_page_t page)
{
    if (page==LAB_WATER) return lab_say_hint(9);
    if (page==LAB_ENGINEER) return lab_say_hint(38);
    return lab_say(page==LAB_BALANCE ? LAB_TILT : page==LAB_SHADOW ? LAB_LIGHT : LAB_ROLL);
}

static void click(lab_t *g,int button,unsigned now)
{
    family_t *f=&g->family;
    if (button==HELP) {
        if (!g->active) g->sound_error=!help(g->page);
    } else if (button==REPLAY) {
        release(g,f->card&255,now);
    } else if (button==PASS) {
        unsigned demo=f->last_start;
        if (!demo && family_replay(g)) demo=f->card&255;
        uint32_t card=CARD_V1|((g->page-LAB_BALL)*ROOM)|(f->alternate ? ALTERNATE : 0)|demo;
        bool write=(card!=f->card || f->save_failed) && !f->incompatible;
        bool incompatible=f->incompatible;
        lab_family(g,now,card);
        f->save=write;
        f->incompatible=incompatible;
    } else {
        family_t old=*f;
        bool next=button==NEXT_TOY;
        lab_page_t page=next ? (g->page==LAB_ENGINEER ? LAB_BALL : g->page+1) : g->page;
        bool alternate=button==GOAL ? !old.alternate : old.alternate;
        setup(g,page,!next && alternate,now);
        f->incompatible=old.incompatible;
        f->save_failed=old.save_failed;
        f->card=old.card;
        f->handed=old.handed && button==RETRY;
        if (!next) {
            f->last_peak=old.last_peak;
            f->last_start=old.last_start;
        }
    }
}

static void play(lab_t *g,int x,int y,bool first,bool pressed,unsigned now)
{
    if (g->page==LAB_ENGINEER && g->solved) return;
    g->solved=false;
    g->last_x=x; g->last_y=y;
    if (g->page==LAB_SHADOW) {
        lab_project(g,x);
        if (!pressed) lab_match(g);
        return;
    }
    if (g->page==LAB_BALANCE) {
        // The left crate is fixed. The same right crate can move to five
        // measured distances, using the original torque and damping.
        int arm=((x-240+LAB_ARM_STEP/2)/LAB_ARM_STEP)*LAB_ARM_STEP;
        g->arm[1]=arm<LAB_MIN_ARM ? LAB_MIN_ARM : arm>LAB_MAX_ARM ? LAB_MAX_ARM : arm;
    } else {
        world_event_t e=first ? WORLD_DOWN : pressed ? WORLD_MOVE : WORLD_UP;
        experiments[g->page].touch(g,x,y,e);
    }
    if (!g->active) { g->last_ms=now; g->remainder=0; }
    g->active=true;
}

bool family_pointer(lab_t *g,int x,int y,bool pressed,unsigned now)
{
    family_t *f=&g->family;
    bool first=!g->held;
    if (first) {
        if (!pressed || (unsigned)x>=480 || (unsigned)y>=480) return false;
        g->held=true;
        g->moved=false;
        g->origin_x=x;
        g->origin_y=y;
        g->drag=target(g,x,y);
    }
    if ((unsigned)x>=480 || (unsigned)y>=480) {
        if (g->drag==BALL || g->drag==PLAY_AREA) click(g,RETRY,now);
        g->held=pressed;
        g->drag=NONE;
        return true;
    }
    if (abs(x-g->origin_x)>SLOP || abs(y-g->origin_y)>SLOP) g->moved=true;
    g->held=pressed;
    int button=g->drag;
    if (!pressed) g->drag=NONE;
    if (!button) return false;
    f->prompt=false;
    f->idle=0;
    if (button==PLAY_AREA) play(g,x,y,first,pressed,now);
    else if (button==BALL) {
        int start=placement(x,y);
        if (!pressed) release(g,start,now);
        else {
            lab_set_ball(g,start);
            g->solved=false;
        }
    } else if (!pressed && !g->moved && target(g,x,y)==button) click(g,button,now);
    return true;
}
