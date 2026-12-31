// SPDX-License-Identifier: Apache-2.0
#include "world.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static lab_t g;
static uint16_t frame[480*480];
static unsigned hashes[15];
const uint8_t *port_pictures(size_t *size) { *size=0; return NULL; }

static void advance(int n)
{
    while (n-- && !g.solved) {
        ++g.world.ticks;
        engineer_step(&g);
        g.world.pulse=false;
    }
}

static void tap(int x,int y)
{
    g.held=true;
    engineer_touch(&g,x,y,WORLD_DOWN);
    engineer_touch(&g,x+1,y-1,WORLD_MOVE);
    engineer_draw(&g,frame);
    g.held=false;
    engineer_touch(&g,x,y,WORLD_UP);
    advance(35);
}

static void capture(const char *state)
{
    engineer_draw(&g,frame);
    if (g.variant || !getenv("LAB_CAPTURE")) return;
    char name[96];
    snprintf(name,sizeof name,"build-tests/engineer-%d-%s.rgb565",g.level,state);
    FILE *out=fopen(name,"wb");
    assert(out && fwrite(frame,1,sizeof frame,out)==sizeof frame && !fclose(out));
}

static void start(int stage,unsigned seed)
{
    g=(lab_t){.page=LAB_ENGINEER,.level=stage,.variant=seed};
    engineer_init(&g);
    advance(500);
    assert(!g.solved);
}

static void switches(int stage)
{
    bool alt=g.variant&1;
    if (stage==1) {
        tap(alt ? 290 : 170,155);
        assert(!g.solved);
        tap(alt ? 170 : 290,296);
    } else if (stage==2) {
        tap(alt ? 150 : 205,155);
        tap(alt ? 269 : 205,275);
        assert(!g.solved);
        tap(320,330);
    } else {
        tap(206,275);
        assert(!g.solved);
        tap(151,155);
    }
}

static void plumbing(int stage,unsigned seed)
{
    // Each char denotes the number of clockwise quarter-turns at a junction.
    static const char *turns[]={"010100000000","211131030000","021002300031"};
    for (int i=0;i<12;i++) {
        int n=turns[stage-4][i]-'0';
        if (stage==4 && i<4 && (seed&1)) n=1-n;
        else if (n && (seed&1)) n=4-n;
        for (int j=0;j<n;j++) tap(120+i%4*80,150+(6-stage)*40+i/4*80);
    }
}

static void program(int stage)
{
    // 0 right, 1 down, 2 left, 3 up. The green arrow runs the program.
    static const char *commands[]={"100","303000","212232110000"};
    const char *p=commands[stage-7];
    for (;*p;p++) {
        int d=*p-'0';
        if ((g.variant&1) && !(d&1)) d^=2;
        tap(130+d*79,329);
    }
    assert(!g.solved);
    tap(449,329);
    for (int j=0;j<16 && !g.solved;j++) {
        advance(25);
        engineer_draw(&g,frame);
    }
}

static void magnets(int stage,unsigned seed)
{
    static const int destinations[][3]={{353},{127,353},{240,353,127}};
    for (int i=0;i<=stage-10;i++) {
        int goal=destinations[stage-10][i];
        if (seed&1) goal=480-goal;
        for (int j=0;j<10 && !g.solved && g.world.v[0]==i;j++) {
            int direction=g.world.f[0]<goal ? 1 : -1;
            int repel=stage==11 || (stage==12 && i==1);
            int x=(direction==1)^repel ? 435 : 45;
            g.held=true;
            engineer_touch(&g,x,210,WORLD_DOWN);
            advance(1);
            engineer_draw(&g,frame);
            for (int k=0;k<350 && (goal-g.world.f[0]-.09f*g.world.f[1])*direction>0;k++)
                advance(1);
            g.held=false;
            engineer_touch(&g,x,210,WORLD_UP);
            advance(90);
        }
    }
}

static void patterns(int stage,unsigned seed)
{
    static const char *fill[]={"01","120","210"};
    for (const char *p=fill[stage-13];*p;p++) tap(110+130*((*p-'0'+seed)%3),305);
}

static void complete(int stage,unsigned seed)
{
    start(stage,seed);
    capture("start");
    if (!seed) {
        unsigned h=0;
        for (int i=100*480;i<360*480;i++) h=31*h+frame[i];
        for (int i=1;i<stage;i++) assert(h!=hashes[i-1]);
        hashes[stage-1]=h;
    }
    if (stage<=3) switches(stage);
    else if (stage<=6) plumbing(stage,seed);
    else if (stage<=9) program(stage);
    else if (stage<=12) magnets(stage,seed);
    else patterns(stage,seed);
    advance(100);
    capture("solved");
    if (!g.solved) fprintf(stderr,"Unsolved engineer stage %d seed %u\n",stage,seed);
    assert(g.solved);
}

static void retries(void)
{
    start(1,0);
    g.world.roll=-90; advance(40);
    assert(!g.solved);
    g.world.roll=0; advance(10);
    g.world.roll=90; advance(40);
    assert(g.solved);
    start(7,0);
    tap(130,329); tap(449,329); advance(100);
    assert(!g.solved);
    tap(130,329); tap(42,329);
    program(7);
    assert(g.solved);
    start(13,0);
    tap(370,305);
    assert(!g.solved);
    patterns(13,0);
    assert(g.solved);
    start(13,0);
    tap(110,305);
    engineer_touch(&g,240,305,WORLD_DOWN);
    engineer_touch(&g,110,305,WORLD_DOWN);
    advance(60);
    assert(g.solved);
}

static void gesture(int x,int y,int twist,bool pulse)
{
    g.world.roll=x;
    g.world.pitch=y;
    g.world.turn=twist;
    g.world.pulse=pulse;
    advance(28);
    g.world.roll=g.world.pitch=g.world.turn=0;
    advance(3);
}

static void sensors(void)
{
    start(2,1);
    tap(295,298);
    assert(g.world.v[1]+g.world.v[2]==1);
    start(4,0);
    gesture(0,75,0,false); // Stay on the one physical pipe row.
    gesture(75,0,0,false);
    gesture(0,0,70,false);
    gesture(75,0,0,false);
    gesture(75,0,0,false);
    gesture(0,0,0,true);
    assert(g.solved);
    start(7,0);
    gesture(0,75,0,false); gesture(75,0,0,false); gesture(75,0,0,false);
    gesture(0,0,0,true); advance(100);
    assert(g.solved);
    start(10,0);
    g.world.roll=80; advance(230);
    g.world.roll=0; advance(60);
    assert(g.solved);
    start(13,0);
    gesture(-75,0,0,false);
    gesture(0,75,0,false);
    assert(g.solved);
}

static void explore(void)
{
    for (int i=1;i<=15;i++) {
        start(i,4);
        for (int j=0;j<45 && !g.solved;j++) {
            tap(rand()%480,101+rand()%260);
            g.world.roll=rand()%201-100;
            g.world.pitch=rand()%201-100;
            g.world.turn=rand()%201-100;
            g.world.pulse=rand()%2;
            advance(28);
            g.world.roll=g.world.pitch=g.world.turn=0;
            advance(4);
            assert(isfinite(g.world.f[0]));
        }
    }
}

int main(void)
{
    for (unsigned seed=0;seed<6;seed++)
        for (int level=1;level<=15;level++) complete(level,seed);
    retries();
    sensors();
    explore();
    puts("Engineer: 15 stages × 6 seeds, sensors, recovery and drawing PASS");
}
