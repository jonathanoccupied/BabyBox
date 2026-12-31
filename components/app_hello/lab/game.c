// SPDX-License-Identifier: Apache-2.0
#include "physics.h"
#include "family.h"
#include "levels.h"
#include "world.h"
#include <stdlib.h>

enum { MAX_GAP_MS=100, TAP_SLOP=18 };

static void speak(lab_t *s,lab_cue_t cue)
{
    s->cue=cue;
    s->sound_error=!lab_say(cue);
}

static void start(lab_t *s,lab_page_t page,int level,unsigned now)
{
    static const lab_cue_t intro[]={LAB_WELCOME,LAB_ROLL,LAB_POND,LAB_SCALE,LAB_LIGHT};
    lab_level(s,page,level,now);
    if (!advanced(s)) speak(s,intro[page]);
}

void lab_open(lab_t *s,unsigned now) { lab_open_seed(s,now,0); }

bool lab_back(lab_t *s,unsigned now)
{
    if (s->page==LAB_MENU || s->family.enabled) return false;
    if (s->picker || s->hint) {
        s->picker=s->hint=false;
        s->last_ms=now;
        return true;
    }
    start(s,LAB_MENU,0,now);
    return true;
}

static void celebrate(lab_t *s)
{
    if (s->solved && s->active) {
        s->active=false;
        s->sound_error=!lab_chime();
    }
}

static void advance(lab_t *s)
{
    if (advanced(s)) {
        ++s->world.ticks;
        experiments[s->page].step(s);
        s->world.pulse=false;
        if (!s->family.enabled) celebrate(s);
        else if (s->solved) s->active=false;
    } else if (s->family.enabled) {
        family_step(s);
    } else {
        lab_cue_t cue=lab_step(s);
        if (cue!=LAB_CUE_COUNT && !s->drag) speak(s,cue);
    }
}

bool lab_tick(lab_t *s,unsigned now)
{
    // Bound work after a slow frame. Unsigned subtraction survives clock wrap.
    unsigned gap=now-s->last_ms;
    s->last_ms=now;
    if (s->family.enabled && !s->active && !s->held && !s->family.prompt) {
        s->family.idle+=gap;
        if (s->family.idle<3500) return false;
        s->family.prompt=true;
        return true;
    }
    if (!s->active || s->picker || s->hint) return false;
    unsigned frame=s->world.ticks/4;
    s->remainder+=gap>MAX_GAP_MS ? MAX_GAP_MS : gap;
    if (s->remainder<LAB_STEP_MS) return false;
    while (s->active && s->remainder>=LAB_STEP_MS) {
        s->remainder-=LAB_STEP_MS;
        advance(s);
    }
    return !advanced(s) || !s->active || frame!=s->world.ticks/4;
}

static lab_page_t tile(int x,int y)
{
    if (x>=108 && x<=228 && y>=15 && y<=96) return LAB_ENGINEER;
    int col=x>=240, row=y>=288;
    int u=x-(col ? 247 : 20), v=y-(row ? 294 : 113);
    if (u<0 || v<0 || u>=213 || v>=168) return LAB_MENU;
    int dx=abs(u-106)-70, dy=abs(v-84)-48;
    if (dx>0 && dy>0 && dx*dx+dy*dy>36*36) return LAB_MENU;
    return (lab_page_t)(1+col+2*row);
}

static bool near(int x,int y,int a,int b)
{
    return abs(x-a)<=48 && abs(y-b)<=48;
}

static bool done(const lab_t *s,lab_page_t page,int level)
{
    return (s->completed[page] & (1u<<(level-1)))!=0;
}

// Interleave worlds at the same difficulty. Skip completed tasks, but never
// count a skip as a solution. A completed route can be played again.
static void journey(lab_t *s,unsigned now)
{
    int level=s->level ? s->level : 1;
    int page=s->page;
    s->journey=true;
    for (int i=0;i<LAB_LEVELS*5;i++) {
        if (++page>5) { page=1; level=level%LAB_LEVELS+1; }
        if (level<=lab_limit(page) && !done(s,page,level)) {
            start(s,page,level,now);
            return;
        }
    }
    if (++page>5) { page=1; level=level%LAB_LEVELS+1; }
    if (level>lab_limit(page)) { page=1; level=level%LAB_LEVELS+1; }
    start(s,page,level,now);
}

static bool select_level(lab_t *s,int x,int y,unsigned now)
{
    if (near(x,y,422,56) && s->page!=LAB_ENGINEER) {
        s->sheet=1-s->sheet;
        return true;
    }
    if (x<194 || x>=464 || y<104 || y>=464) return false;
    int n=s->sheet*15+1+3*((y-104)/72)+(x-194)/90;
    s->journey=false;
    start(s,s->page,n,now);
    return true;
}

static bool click(lab_t *s,int x,int y,unsigned now)
{
    int ox=s->origin_x,oy=s->origin_y;
    if (s->hint) return lab_back(s,now);
    if (s->picker) return select_level(s,x,y,now);
    if (s->page!=LAB_MENU && x>=110 && x<=370 && y<=96) {
        s->picker=true;
        s->sheet=(s->level-1)/15;
        return true;
    }
    if (near(ox,oy,422,56) && near(x,y,422,56)) {
        if (advanced(s)) {
            s->hint=true;
            // The first four themes skip the introductory group. Engineers start at 1.
            unsigned group=(s->page-1)*9+(s->level-(s->page==LAB_ENGINEER ? 1 : 4))/3;
            s->sound_error=!lab_say_hint(group);
        } else speak(s,s->cue);
        return true;
    }
    if (s->page==LAB_MENU) {
        if (x>=252 && x<=372 && y>=15 && y<=96) { journey(s,now); return true; }
        lab_page_t page=tile(x,y);
        if (page==LAB_MENU || page!=tile(ox,oy)) return false;
        int n=1;
        while (n<=lab_limit(page) && done(s,page,n)) ++n;
        start(s,page,n<=lab_limit(page) ? n : 1,now);
        return true;
    }
    if (near(ox,oy,LAB_RETRY_X,LAB_BUTTON_Y) && near(x,y,LAB_RETRY_X,LAB_BUTTON_Y)) {
        start(s,s->page,s->level,now);
        return true;
    }
    if (!near(ox,oy,LAB_NEXT_X,LAB_BUTTON_Y) || !near(x,y,LAB_NEXT_X,LAB_BUTTON_Y)) return false;
    if (s->journey) { journey(s,now); return true; }
    if (s->level==lab_limit(s->page)) return lab_back(s,now);
    start(s,s->page,s->level+1,now);
    return true;
}

static int selection(const lab_t *s,int x,int y)
{
    if (s->page==LAB_BALL && y>=106 && y<362) {
        if (near(x,y,(int)s->x,(int)s->y)) return 1;
        return y<=336 && x>=37 && x<=206;
    }
    if (s->page==LAB_WATER && y>=106 && y<=221 && x>=28 && x<=452)
        return 1+s->tray[x<170 ? 0 : x<308 ? 1 : 2];
    if (s->page==LAB_WATER && s->level>1 && y>221 && y<360) {
        for (int i=0;i<3;i++)
            if (s->water_y[i]>0 && near(x,y,lab_item_x(s,i),(int)s->water_y[i])) return i+1;
    }
    if (s->page==LAB_BALANCE && y>=106 && y<=310 && abs(x-240)>=25) return 1;
    return s->page==LAB_SHADOW && y>=108 && y<358;
}

static int start_position(const lab_t *s,int x,int y)
{
    // Project onto the steep left slope. A vertical drag works as well as
    // dragging precisely along the track.
    if (s->level>1) return (x-LAB_START)+(y-136)<85 ? LAB_START : LAB_LOW;
    int delta=((x-LAB_START)*67+(y-155)*127)*67/(67*67+127*127);
    if (delta<11) return LAB_START;
    if (delta>56) return LAB_LOW;
    return LAB_START+delta;
}

static void adjust_arm(lab_t *s,int x)
{
    int side=s->origin_x>LAB_PIVOT;
    s->moving_side=side;
    int arm=side ? x-LAB_PIVOT : LAB_PIVOT-x;
    arm=((arm+LAB_ARM_STEP/2)/LAB_ARM_STEP)*LAB_ARM_STEP;
    s->arm[side]=arm<LAB_MIN_ARM ? LAB_MIN_ARM : arm>LAB_MAX_ARM ? LAB_MAX_ARM : arm;
    s->active=true;
}

static void play(lab_t *s,int x,int y,bool tap,unsigned now)
{
    int item=s->drag-1;
    s->drag=0;
    s->last_ms=now;
    s->remainder=s->elapsed_ms=0;
    s->attempts++;
    if (s->page==LAB_BALL) {
        lab_set_ball(s,start_position(s,x,y));
        s->active=true;
    } else if (s->page==LAB_WATER) {
        lab_drop(s,item,tap ? 160 : y);
    } else if (s->page==LAB_BALANCE) {
        int side=s->origin_x>LAB_PIVOT;
        s->moving_side=side;
        if (tap && s->level==1) s->blocks[side]=(s->blocks[side]+1)%3;
        else if (tap && abs(abs(x-LAB_PIVOT)-s->arm[side])<16)
            s->arm[side]=s->arm[side]<LAB_MAX_ARM ? s->arm[side]+LAB_ARM_STEP : LAB_MIN_ARM;
        else adjust_arm(s,x);
        s->active=true;
    } else if (s->page==LAB_SHADOW) {
        if (tap && s->level==1 && abs(x-s->rabbit_x)<=50) x=s->rabbit_x<230 ? 304 : 155;
        lab_project(s,x);
        lab_match(s);
        int change=s->shadow_height-s->initial_height;
        speak(s,change>0 ? LAB_BIG : change<0 ? LAB_SMALL : LAB_LIGHT);
    }
}

static bool move(lab_t *s,int x,int y)
{
    if (!s->drag || (s->last_x==x && s->last_y==y)) return false;
    s->last_x=x;
    s->last_y=y;
    if (s->page==LAB_BALL) {
        // Follow a finger lifting the ball out of the valley before it
        // reaches the two suggested starting heights on the left slope.
        int start=start_position(s,x,y);
        if (s->origin_x>LAB_LOW && start==LAB_LOW && x>LAB_LOW) start=x;
        lab_set_ball(s,start);
    }
    if (s->page==LAB_SHADOW) {
        lab_project(s,x);
        lab_match(s);
    }
    if (s->page==LAB_BALANCE) adjust_arm(s,x);
    return true;
}

bool lab_pointer(lab_t *s,int x,int y,bool pressed,unsigned now)
{
    if (s->family.enabled) return family_pointer(s,x,y,pressed,now);
    if (!s->held) {
        if (!pressed || (unsigned)x>=480 || (unsigned)y>=480) return false;
        s->held=true;
        s->moved=false;
        s->initial_height=s->shadow_height;
        s->origin_x=s->last_x=x;
        s->origin_y=s->last_y=y;
        if (s->hint || s->picker) { s->drag=0; return false; }
        if (advanced(s)) {
            s->drag=!s->solved && y>=101 && y<=360;
            if (s->drag) {
                experiments[s->page].touch(s,x,y,WORLD_DOWN);
                celebrate(s);
            }
            return s->drag!=0;
        }
        s->drag=selection(s,x,y);
        if (s->drag && s->page==LAB_BALL) {
            if (near(x,y,(int)s->x,(int)s->y)) s->active=false;
            else lab_set_ball(s,start_position(s,x,y));
        }
        return s->drag!=0;
    }
    x=x<0 ? 0 : x>479 ? 479 : x;
    y=y<0 ? 0 : y>479 ? 479 : y;
    if (abs(x-s->origin_x)>TAP_SLOP || abs(y-s->origin_y)>TAP_SLOP) s->moved=true;
    if (s->drag && advanced(s)) {
        s->held=pressed;
        s->last_x=x; s->last_y=y;
        if (!s->solved) {
            experiments[s->page].touch(s,x,y,pressed ? WORLD_MOVE : WORLD_UP);
            celebrate(s);
        }
        if (!pressed) s->drag=0;
        return true;
    }
    if (pressed) return s->moved && move(s,x,y);
    s->held=false;
    if (!s->drag) return !s->moved && click(s,x,y,now);
    play(s,x,y,!s->moved,now);
    return true;
}
