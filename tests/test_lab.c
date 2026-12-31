// SPDX-License-Identifier: Apache-2.0
#include "lab.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

static unsigned now=UINT_MAX-600, plays;
static lab_t s;
static bool muted;
static lab_cue_t latest;
bool lab_say(lab_cue_t cue)
{
    assert((unsigned)cue<LAB_CUE_COUNT);
    latest=cue;
    ++plays;
    return !muted;
}

static void move(int x,int y) { lab_pointer(&s,x,y,true,now); }
static void lift(int x,int y) { lab_pointer(&s,x,y,false,now); }
static void tap(int x,int y) { move(x,y); lift(x,y); }
static void wait_ms(unsigned ms)
{
    for(unsigned i=0;i<ms;i+=20) {
        now+=20;
        lab_tick(&s,now);
        assert(s.angle>=-11.1f && s.angle<=11.1f);
        assert(s.x>=0 && s.x<=400);
    }
}

static void check_menu(void)
{
    lab_open(&s,now);
    assert(s.page==LAB_MENU && latest==LAB_WELCOME);
    assert(!lab_back(&s,now) && !lab_tick(&s,now));
    tap(240,240);
    tap(240,60);
    tap(20,113); // rounded corner
    move(127,196); lift(360,196);
    move(-1,120); lift(127,196);
    move(127,196); move(15,45); lift(127,196);
    assert(s.page==LAB_MENU);
    muted=true;
    tap(422,56);
    assert(s.sound_error && plays==2);
    muted=false;
    tap(422,56);
    assert(!s.sound_error && plays==3);
}

static void check_ball(void)
{
    tap(126,196);
    assert(s.page==LAB_BALL && latest==LAB_ROLL);
    assert(fabsf(lab_track_y(91)-155)<.1f && fabsf(lab_track_y(158)-282)<.1f);
    assert(fabsf(lab_track_y(240)-348)<.1f && fabsf(lab_track_y(385)-250)<.1f);
    for (int i=1;i<480;i++) {
        float dy=lab_track_y(i)-lab_track_y(i-1);
        assert((i<=240 ? dy>=0 : dy<=0) && fabsf(dy)<2.4f);
    }
    move(91,155);
    move(158,282);
    assert(s.held && s.drag && !s.active && s.x==158);
    lift(158,282);
    assert(s.active && s.attempts==1 && !s.high);
    assert(!lab_tick(&s,now+3));
    unsigned count=plays;
    wait_ms(1500);
    assert(!s.rang && latest==LAB_HIGHER && s.peak_x>240 && s.peak_x<375);
    float low=s.peak_y;
    wait_ms(3500);
    assert(!s.active && s.x==240 && s.peak_y==low && plays==count+1);
    tap(422,56);
    assert(latest==LAB_HIGHER && plays==count+2);
    move(240,348);
    assert(s.held && s.drag && s.x==240);
    move(192,324);
    assert(s.x>158 && s.x<240);
    move(91,155);
    lift(91,155);
    assert(s.high && !s.rang && s.active && s.attempts==2);
    wait_ms(1500);
    assert(s.rang && latest==LAB_DING && s.peak_y<low);
    wait_ms(3500);
    assert(!s.active && s.rang && plays==count+3);
    tap(158,282);
    now+=2000;
    assert(lab_tick(&s,now) && s.elapsed_ms<=120);
    tap(155,410);
    assert(!s.active && !s.rang && !s.attempts && latest==LAB_ROLL);
    move(91,155); lift(125,211);
    assert(s.x>91 && s.x<158);
    assert(lab_back(&s,now) && s.page==LAB_MENU);
    wait_ms(4000);
    assert(latest==LAB_WELCOME);
}

static void check_water(void)
{
    tap(353,196);
    assert(s.page==LAB_WATER && latest==LAB_POND);
    tap(101,160);
    wait_ms(480);
    assert(s.splash[0]>0 && s.water_y[0]>261);
    wait_ms(1700);
    assert(!s.active && s.water_y[0]==261 && latest==LAB_FLOAT);
    move(377,160); move(318,282);
    assert(s.drag==2 && s.last_x==318 && s.last_y==282);
    lift(318,282);
    wait_ms(1800);
    assert(s.water_y[1]==416 && latest==LAB_SINK);
    tap(240,160);
    wait_ms(2000);
    assert(s.water_y[0]==261 && s.water_y[1]==416 && s.water_y[2]==251);
    assert(!s.active && s.splash[1]==0 && latest==LAB_FLOAT && s.attempts==3);
    tap(377,160);
    tap(240,160);
    wait_ms(2000);
    assert(!s.active && s.water_y[1]==416 && s.water_y[2]==251);
    tap(101,160);
    tap(155,410);
    wait_ms(2000);
    assert(!s.active && !s.water_y[0] && !s.water_y[1] && !s.water_y[2]);
    assert(lab_back(&s,now));
}

static void check_scale(void)
{
    tap(126,378);
    assert(s.page==LAB_BALANCE && latest==LAB_SCALE && s.angle<0 && s.blocks[0]==2);
    tap(368,130);
    wait_ms(1800);
    assert(s.angle==0 && s.blocks[1]==2 && !s.active && latest==LAB_LEVEL);
    tap(112,188);
    wait_ms(1800);
    assert(s.blocks[0]==0 && s.angle>0 && latest==LAB_TILT);
    tap(112,188);
    wait_ms(1800);
    assert(s.blocks[0]==1 && s.angle>0);
    tap(155,410);
    move(112,188); move(176,188); move(112,188); lift(112,188);
    assert(s.arm[0]==128 && s.blocks[0]==2);
    wait_ms(1800);
    assert(s.angle<0 && s.blocks[0]==2 && s.blocks[1]==1 && s.arm[1]==128);
    unsigned count=plays;
    move(112,192); move(130,181); move(176,185);
    wait_ms(500);
    assert(plays==count && s.arm[0]==64);
    lift(176,185);
    wait_ms(1800);
    assert(s.angle==0 && s.blocks[0]==2 && s.blocks[1]==1 && latest==LAB_LEVEL);
    move(368,185); move(452,185); lift(452,185);
    wait_ms(1800);
    assert(s.arm[1]==160 && s.angle>0);
    assert(lab_back(&s,now));
}

static void check_shadow(void)
{
    tap(353,378);
    assert(s.page==LAB_SHADOW && s.rabbit_x==196 && latest==LAB_LIGHT);
    unsigned count=plays;
    move(196,235); move(50,235);
    assert(s.rabbit_x==155 && s.shadow_height==310);
    int height=s.shadow_height;
    for (int x=156;x<400;x++) {
        move(x,235);
        assert(s.shadow_height<=height && s.shadow_height>=145);
        height=s.shadow_height;
    }
    assert(plays==count && s.rabbit_x==304 && height==145);
    lift(391,235);
    assert(latest==LAB_SMALL && s.attempts==1);
    tap(304,235);
    assert(s.rabbit_x==155 && latest==LAB_BIG);
    tap(155,235);
    assert(s.rabbit_x==304 && latest==LAB_SMALL);
    move(304,235); move(250,235); lift(250,235);
    assert(s.rabbit_x==250 && latest==LAB_BIG);
    move(250,235); move(INT_MIN,225); lift(INT_MIN,225);
    assert(s.rabbit_x==155 && latest==LAB_BIG);
    move(155,235); move(210,235); lift(210,235);
    assert(s.rabbit_x==210 && latest==LAB_SMALL);
    move(210,235); move(290,235); move(210,235); lift(210,235);
    assert(s.rabbit_x==210 && latest==LAB_LIGHT);
    move(210,235); move(INT_MAX,235); lift(INT_MAX,235);
    assert(s.rabbit_x==304 && latest==LAB_SMALL);
    move(304,235); move(475,235); lift(475,235);
    assert(s.rabbit_x==304 && latest==LAB_LIGHT);
    tap(155,410);
    assert(s.rabbit_x==196 && latest==LAB_LIGHT);
    assert(lab_back(&s,now) && !lab_back(&s,now));
}

static void next_level(void) { tap(325,410); }
static void check_variants(void)
{
    lab_open_seed(&s,now,0);
    tap(126,196);
    int x=(int)s.x;
    assert(s.level==1 && !s.solved);
    tap(91,155);
    wait_ms(1800);
    assert(s.solved && s.rang);
    tap(155,410);
    assert(!s.solved && s.x==x);
    assert(lab_back(&s,now));
    tap(126,196);
    assert(s.x!=x && s.level==1);
    assert(lab_back(&s,now));
    tap(353,196);
    int item=s.tray[0];
    assert(lab_back(&s,now));
    tap(353,196);
    assert(item!=s.tray[0]);
    assert(lab_back(&s,now));
    tap(126,378);
    int left=s.blocks[0];
    assert(lab_back(&s,now));
    tap(126,378);
    assert(left!=s.blocks[0]);
    assert(lab_back(&s,now));
    tap(353,378);
    int height=s.target_height;
    assert(lab_back(&s,now));
    tap(353,378);
    assert(s.target_height!=height);
}

static void check_tracks(void)
{
    for (int i=0;i<6;i++) {
        lab_open_seed(&s,now,i);
        tap(126,196);
        for (int j=1;j<=3;j++) {
            assert(s.page==LAB_BALL && s.level==j && s.star_count==j-1);
            assert(!s.stars && !s.rang);
            for (int x=0;x<480;x++) {
                float y=lab_path_y(&s,x);
                assert(y>=99 && y<=350);
            }
            tap(91,155);
            wait_ms(2600);
            assert(s.rang && s.solved && s.stars==(1u<<(j-1))-1);
            next_level();
        }
        assert(s.level==4 && lab_back(&s,now));
    }
    tap(126,196);
    next_level();
    tap(158,230);
    lab_motion(&s,INT_MAX);
    assert(s.tilt==100);
    wait_ms(2000);
    assert(s.solved && s.rang);
    lab_motion(&s,INT_MIN);
    assert(s.tilt==-100);
    tap(155,410);
    assert(!s.solved && !s.stars && !s.tilt && s.level==2);
    next_level();
    tap(158,230);
    wait_ms(6000);
    assert(!s.active && !s.solved);
    lab_motion(&s,95);
    wait_ms(2200);
    assert(s.rang && s.solved);
    assert(lab_back(&s,now));
}

static void check_cargo(void)
{
    lab_open_seed(&s,now,0);
    tap(353,196);
    tap(101,160);
    wait_ms(1800);
    assert(!s.solved);
    tap(377,160);
    wait_ms(1800);
    assert(s.solved);
    next_level();
    assert(s.target_item==2 && s.tray[0]==2);
    tap(101,160);
    wait_ms(1800);
    float y=s.water_y[2];
    assert(!s.solved && !s.cargo[2]);
    tap(101,160);
    wait_ms(2400);
    assert(s.solved && s.cargo[2]==1 && s.water_y[2]>y && s.water_y[2]<310);
    next_level();
    assert(s.target_item==0 && s.tray[1]==0 && s.level==3);
    tap(240,160);
    wait_ms(2000);
    assert(!s.cargo[0] && s.water_y[0]==261);
    tap(240,160);
    wait_ms(2000);
    assert(s.cargo[0]==1 && s.water_y[0]>261 && !s.solved);
    tap(240,160);
    wait_ms(3000);
    assert(s.cargo[0]==2 && s.water_y[0]>390 && latest==LAB_SINK && s.solved);
    tap(240,160);
    wait_ms(2000);
    assert(s.cargo[0]==0 && s.water_y[0]==261);
    next_level();
    assert(s.level==4 && lab_back(&s,now));
    assert(s.page==LAB_MENU);
}

static void check_moments(void)
{
    lab_open_seed(&s,now,0);
    tap(126,378);
    next_level();
    assert(s.level==2 && s.arm[0]==64 && s.arm[1]==128 && !s.solved);
    move(176,190); move(112,190); lift(112,190);
    wait_ms(1500);
    assert(s.solved && s.angle==0 && s.blocks[0]==s.blocks[1]);
    next_level();
    assert(!s.solved && s.level==3 && s.blocks[0]==2 && s.blocks[1]==1);
    move(112,190); lift(176,190);
    wait_ms(1500);
    assert(s.solved && s.angle==0 && s.blocks[0]==2 && s.blocks[1]==1);
    next_level();
    assert(s.level==4 && lab_back(&s,now));
    assert(s.page==LAB_MENU);
}

static void check_motion(void)
{
    for (unsigned seed=0;seed<6;seed++) {
        lab_open_seed(&s,now,seed);
        tap(353,196);
        assert(lab_item_x(&s,s.tray[0])==80 && lab_item_x(&s,s.tray[1])==240);
        assert(lab_item_x(&s,s.tray[2])==400);
        tap(101,160);
        tap(240,160);
        tap(377,160);
        wait_ms(2000);
        assert(s.solved && !s.active);
        int before=s.water_y[0];
        lab_motion(&s,80);
        assert(lab_waterline(&s,0)>261 && lab_waterline(&s,479)<261);
        wait_ms(2200);
        assert(s.water_y[0]==before+lab_waterline(&s,lab_item_x(&s,0))-261);
        assert(s.water_y[1]==416);
        next_level();
        int goal=s.target_item;
        int x=lab_item_x(&s,goal);
        tap(x,160);
        wait_ms(2100);
        tap(x,(int)s.water_y[goal]);
        wait_ms(2400);
        assert(s.solved && s.cargo[goal]==1);
        unsigned count=plays;
        lab_motion(&s,-80);
        wait_ms(2500);
        assert(plays==count);
        assert(lab_back(&s,now));
        tap(126,378);
        next_level();
        assert(s.blocks[0]==s.blocks[1]);
        int sign=s.moving_side ? 1 : -1;
        for (int i=0;i<4 && !s.solved;i++) {
            lab_motion(&s,sign*90);
            lab_motion(&s,sign*70);
            wait_ms(1400);
            lab_motion(&s,0);
        }
        assert(s.solved && s.angle==0);
        next_level();
        for (int i=0;i<4 && !s.solved;i++) {
            lab_motion(&s,-sign*80);
            wait_ms(1400);
            lab_motion(&s,0);
        }
        assert(s.solved && s.angle==0 && s.blocks[0]!=s.blocks[1]);
    }
}

static void check_targets(void)
{
    lab_open_seed(&s,now,0);
    tap(353,378);
    static const int positions[]={155,188,225};
    for (int i=0;i<3;i++) {
        assert(s.level==i+1 && !s.solved);
        move(s.rabbit_x,250); move(positions[i],250); lift(positions[i],250);
        assert(s.solved && abs(s.target_height-s.shadow_height)<=1);
        move(s.rabbit_x,250); move(304,250); lift(304,250);
        assert(!s.solved); // Matching is live, sliding past cannot complete the puzzle.
        next_level();
    }
    assert(s.level==4 && lab_back(&s,now));
    tap(353,378);
    int start=s.rabbit_x;
    lab_motion(&s,-5);
    wait_ms(300);
    assert(s.rabbit_x==start);
    lab_motion(&s,80);
    wait_ms(2000);
    assert(s.rabbit_x==304);
    lab_motion(&s,-80);
    wait_ms(2000);
    assert(s.rabbit_x==155);
    lab_motion(&s,0);
    assert(lab_back(&s,now));
}

const uint8_t *port_pictures(size_t *n) { *n=0; return NULL; }
bool lab_chime(void) { return true; }

static int hint_index=-1;
bool lab_say_hint(unsigned index) { hint_index=(int)index; return index!=40; }

static void expedition(void)
{
    lab_open(&s,now);
    s.completed[LAB_BALL]=7;
    tap(126,196);
    assert(s.level==4 && s.page==LAB_BALL);
    tap(240,56);
    assert(s.picker && !s.sheet);
    assert(!lab_tick(&s,now+100));
    tap(422,56);
    assert(s.picker && s.sheet==1);
    tap(403,410);
    assert(s.level==30 && !s.picker);
    tap(422,56);
    assert(hint_index==8 && !s.sound_error);
    assert(s.hint && lab_back(&s,now) && !s.hint);
    tap(240,56);
    assert(s.picker && lab_back(&s,now) && !s.picker);
    next_level();
    assert(s.page==LAB_MENU);
    tap(170,55);
    assert(s.page==LAB_ENGINEER);
    for (int j=1;j<=15;j++) {
        assert(s.level==j);
        tap(422,56);
        assert(s.hint && hint_index==36+(j-1)/3);
        assert(s.sound_error==(hint_index==40));
        assert(lab_back(&s,now));
        next_level();
    }
    assert(s.page==LAB_MENU);
    tap(306,56);
    assert(s.journey && s.page==LAB_WATER && s.level==1);
    next_level();
    assert(s.page==LAB_BALANCE && s.level==1);
    assert(lab_back(&s,now) && !s.journey);
    tap(126,196);
    move(239,200); move(240,200); lift(240,200);
    wait_ms(1600);
    tap(60,200); wait_ms(1600);
    assert(s.solved);
}

int main(void)
{
    expedition(); plays=0;
    check_menu();
    check_ball();
    check_water();
    check_scale();
    check_shadow();
    check_variants();
    check_tracks();
    check_cargo();
    check_moments();
    check_targets();
    check_motion();
    puts("Lab menu, gestures, dynamics, feedback and replay PASS");
}
