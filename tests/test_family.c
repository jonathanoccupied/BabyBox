// SPDX-License-Identifier: Apache-2.0
#include "lab.h"
#include "physics.h"
#include "progress.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static unsigned now=UINT_MAX-700, bells, words;
static bool mute;
static lab_t g;

bool lab_say_hint(unsigned i) { assert(i==9 || i==38); ++words; return true; }
bool lab_chime(void) { ++bells; return !mute; }
bool lab_say(lab_cue_t cue) { assert(cue==LAB_ROLL || cue==LAB_LIGHT || cue==LAB_TILT); ++words; return !mute; }
const uint8_t *port_pictures(size_t *n) { *n=0; return NULL; }

static void tap(int x,int y)
{
    lab_pointer(&g,x,y,true,now);
    lab_pointer(&g,x,y,false,now);
}

static unsigned wait_ms(unsigned ms)
{
    unsigned frames=0;
    for (unsigned i=0;i<ms;i+=20) {
        lab_motion(&g,100);
        now+=20;
        if (lab_tick(&g,now) && g.active) ++frames;
        assert(!g.tilt && !lab_earned(&g));
        if (g.active) assert(!g.solved);
    }
    return frames;
}

static void sweep(void)
{
    for (int seed=0;seed<6;seed++) {
        lab_prepare(&g,seed);
        g.completed[LAB_WATER]=7;
        for (int alternate=0;alternate<=1;alternate++) {
            lab_family(&g,now,0);
            if (alternate) tap(240,168);
            assert(g.family.alternate==alternate && g.variant==0 && !g.active && !g.solved);
            for (int x=91;x<=211;x++) {
                unsigned before=bells;
                tap(x,(int)lab_track_y(x));
                assert(g.active && (int)g.x==x);
                wait_ms(5000);
                assert(!g.active && g.x==LAB_PIVOT && g.peak_x>LAB_PIVOT);
                assert(g.rang==(x<=129) && bells==before+g.rang);
                assert(g.solved==(g.rang!=alternate) && !lab_earned(&g));
            }
            assert(g.completed[LAB_WATER]==7 && g.next_variant[LAB_BALL]==(unsigned)seed);
            assert(!lab_back(&g,now));
        }
    }
    assert(!words);
}

static void share(void)
{
    lab_family(&g,now,0);
    tap(240,55);
    lab_pointer(&g,91,155,true,now);
    lab_pointer(&g,158,282,true,now);
    wait_ms(4000);
    assert(g.x==158 && !g.active && !g.solved && !g.family.prompt);
    lab_pointer(&g,158,282,false,now);
    wait_ms(1500);
    assert(g.active && !g.rang && !g.solved);
    tap(82,407);
    assert(!g.active && !g.solved && !g.family.last_peak);
    wait_ms(5000);
    assert(g.family.prompt && !words);
    tap(422,56);
    assert(words==1 && !g.family.prompt);
    tap(158,282);
    wait_ms(5000);
    assert(g.solved && g.family.last_start==158 && g.family.last_peak>240);
    tap(91,155);
    assert(g.family.last_start==158 && !g.solved);
    wait_ms(5000);
    assert(g.rang && !g.solved && g.family.last_start==91);
    tap(158,282);
    wait_ms(5000);
    tap(396,408);
    uint32_t saved=g.family.card;
    assert(saved && g.family.save && g.family.handed && !g.solved);
    assert(!g.family.last_peak && !g.peak_x && !g.active && g.x==91 && g.family.alternate);
    assert(!lab_back(&g,now));
    lab_family(&g,now,saved);
    assert(g.family.handed && g.family.alternate && !g.family.last_peak && !g.family.save);
    tap(398,404);
    assert(g.family.card==saved && !g.family.save); // handing back keeps a demonstration
    tap(240,431);
    assert(g.active && g.x==158);
    wait_ms(5000);
    assert(g.solved && !g.rang);
    tap(240,168);
    assert(!g.family.alternate && !g.solved);
    mute=true;
    tap(91,155);
    wait_ms(5000);
    assert(g.rang && g.sound_error && g.solved);
    tap(396,408);
    assert(!g.family.alternate && g.family.handed);
    tap(240,431);
    assert(g.active && g.x==91);
    assert(!lab_back(&g,now));
    lab_family(&g,now,UINT32_MAX);
    assert(g.family.incompatible && !g.active);
    tap(396,408);
    assert(!g.family.save && g.family.incompatible);
    lab_family(&g,now,0);
    tap(396,408);
    tap(240,431);
    assert(!g.active && !g.solved); // no demonstration to replay
    lab_pointer(&g,90,150,true,now);
    lab_pointer(&g,-10,40,false,now);
    wait_ms(5000);
    assert(!g.active && !g.solved && !g.family.last_peak);
}

static void move_to(int x,int y,int u,int v)
{
    lab_pointer(&g,x,y,true,now);
    lab_pointer(&g,u,v,true,now);
    assert(!g.solved);
    lab_pointer(&g,u,v,false,now);
}

static void try_goal(int page,int alternate,bool right)
{
    bool second=right ? alternate : !alternate;
    if (page==LAB_WATER) {
        tap(120,143);
        if (second) tap(360,143);
    } else if (page==LAB_BALANCE) {
        move_to(368,196,second ? 400 : 304,196);
        assert(g.arm[0]==128 && g.blocks[0]==1 && g.blocks[1]==1);
    } else if (page==LAB_SHADOW) {
        move_to(226,236,second ? 304 : 155,236);
    } else {
        tap(209,329);
        tap(second ? 288 : 130,329);
        tap(second ? 288 : 130,329);
        assert(!g.solved);
        tap(449,329);
    }
    unsigned frames=wait_ms(2400);
    if (page==LAB_WATER || page==LAB_ENGINEER) assert(frames>0);
    assert(g.solved==right && !g.active);
}

static void rooms(void)
{
    lab_family(&g,now,0);
    mute=false;
    unsigned before=bells;
    for (int page=LAB_WATER;page<=LAB_ENGINEER;page++) {
        tap(240,430);
        for (int alternate=0;alternate<=1;alternate++) {
            if (alternate) tap(240,55);
            wait_ms(1000);
            assert((int)g.page==page && !g.solved && !g.active);
            unsigned spoken=words;
            tap(422,56);
            assert(!g.sound_error && words==spoken+1);
            try_goal(page,alternate,false);
            tap(82,407);
            try_goal(page,alternate,true);
            tap(398,403);
            uint32_t card=g.family.card;
            assert(card && g.family.handed && !g.solved && !g.active && g.family.save);
            assert(!lab_back(&g,now));
            lab_family(&g,now,card);
            assert((int)g.page==page && !g.solved && !g.active && g.family.handed);
            try_goal(page,alternate,true);
            tap(82,407);
            assert(!g.active && !g.solved && g.family.handed);
        }
    }
    tap(240,430);
    assert(g.page==LAB_BALL && !g.solved && bells==before && g.next_variant[LAB_BALL]==5);
    lab_family(&g,now,0x01000c00); // Unknown room.
    assert(g.family.incompatible && g.page==LAB_BALL);
    lab_family(&g,now,0x01000266); // Demonstration is invalid for the boat.
    assert(g.family.incompatible && g.page==LAB_BALL);
}

int main(void)
{
    sweep();
    share();
    rooms();
    puts("Family: 5 rooms x 2 goals, 6 seeds x 121 slope placements, handoff and replay PASS");
}
