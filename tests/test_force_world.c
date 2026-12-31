// SPDX-License-Identifier: Apache-2.0
#include "lab/world.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static lab_t s;
static uint16_t pixels[480*480];
const uint8_t *port_pictures(size_t *size) { *size=0; return NULL; }

static void step(int n)
{
    for (int i=0;i<n;i++) {
        s.world.ticks++;
        force_step(&s);
    }
}

static void drag(int x,int y,int end)
{
    s.held=true;
    s.origin_x=x;
    s.origin_y=y;
    force_touch(&s,x,y,WORLD_DOWN);
    if (end!=x) force_touch(&s,end,y,WORLD_MOVE);
    s.held=false;
    force_touch(&s,end,y,WORLD_UP);
}

static void render(const char *suffix)
{
    force_draw(&s,pixels);
    assert(pixels[0] && pixels[240*480+240]);
    if (s.variant || !getenv("LAB_CAPTURE")) return;
    char path[96];
    snprintf(path,sizeof path,"build-tests/force-%02d-%s.rgb565",s.level,suffix);
    FILE *fp=fopen(path,"wb");
    assert(fp && fwrite(pixels,1,sizeof pixels,fp)==sizeof pixels && !fclose(fp));
}

static void start(int stage,unsigned variant)
{
    s=(lab_t){.page=LAB_BALANCE,.level=stage,.variant=variant};
    force_init(&s);
    step(100);
    assert(!s.solved);
    render("start");
}

static int mirror(int x) { return s.variant%2 ? 480-x : x; }

static void slide(int from,int to,int y)
{
    drag(mirror(60+60*from),y,mirror(60+60*to));
}

static void beams(void)
{
    switch (s.level) {
    case 4: slide(1,s.variant>=4 ? 2 : 3,311); break;
    case 5: slide(3,4,311); break;
    case 6: slide(2,4,311); break;
    case 7: slide(6,4,188); break;
    case 8: slide(0,4,188); break;
    case 9: slide(1,2,188); slide(4,5,188); break;
    case 10: slide(1,3,188); slide(5,3,311); break;
    case 11: slide(1,0,188); slide(4,3,188); slide(2,4,311); break;
    case 12: slide(2,5,188); slide(1,2,188); slide(0,3,188); break;
    }
}

static void tap(int x,int y) { drag(x,y,x); }

static void wheels(void)
{
    if (s.variant>=2) {
        static const int drive_x[]={200,180,170,200,160,180,160,170,150};
        int x=drive_x[s.level-13];
        drag(x,210,x+28*(int)(s.variant/2)*(s.variant%2 ? 1 : -1));
    }
    if (s.level==13) { tap(s.variant%2 ? 200 : 280,210); return; }
    if (s.level==14) {
        for (int j=0;j<3;j++) tap(s.variant%2 ? 270 : 180,210);
        return;
    }
    if (s.level==15) { drag(240,210,240+(s.variant%2 ? 84 : -84)); return; }
    // Teeth, starting dial positions and available disengagement switches.
    static const int configs[][7]={
        {8,8,0, 1,2,0, 1}, {8,8,8, 6,3,5, 1}, {6,6,10, 4,2,7, 2},
        {8,8,8, 1,3,1, 3}, {6,8,10, 5,2,3, 3}, {12,6,10, 4,5,2, 3}
    };
    const int *c=configs[s.level-16];
    int left=c[2] ? 150 : 240;
    if (c[6]&1) tap(left,320);
    if (c[6]&2) tap(330,320);
    render("unhooked");
    for (int i=0;i<3;i++) {
        if (!c[i] || (!i && !(c[6]&1)) || (i==2 && !(c[6]&2))) continue;
        int x=c[2] ? 240 : 240+c[0]*5;
        if (!i) x=240-5*(c[1]+(c[2] ? c[0] : 0))-36;
        if (i==2) x=276+5*(c[1]+c[2]);
        int taps=s.variant%2 ? c[3+i] : c[i]-c[3+i];
        for (int n=0;n<taps;n++) tap(x,210);
    }
    step(80);
    assert(!s.solved); // Targets line up, but the train is still open.
    if (c[6]&1) tap(left,320);
    if (c[6]&2) tap(330,320);
}

static void stacks(void)
{
    static const int target[][3]={
        {-1,-1,3},{-1,3,-1},{4,-1,-1},{4,4,-1},{3,-1,4},{-1,4,5},
        {4,4,3},{3,3,5},{5,4,3}
    };
    for (int j=2;j>=0;j--) {
        int goal=target[s.level-22][j];
        if (goal>=0) tap(mirror(72+42*goal),288-56*j);
    }
}

static void sensors(void)
{
    start(4,0);
    s.world.roll=72; step(40); assert(!s.solved);
    s.world.roll=0; step(1); s.world.roll=65; step(60);
    assert(s.solved);
    start(13,0);
    tap(190,320);
    step(35);
    assert(s.solved);
    start(13,1);
    tap(290,320);
    step(35);
    assert(s.solved);
    start(13,0);
    uint16_t first[100*240];
    tap(280,210);
    step(1);
    render("turning");
    memcpy(first,pixels+480*159,sizeof first);
    step(18);
    render("turning_later");
    assert(memcmp(first,pixels+480*159,sizeof first));
    start(13,0);
    s.world.turn=-81; step(52); assert(s.solved);
    start(13,0);
    s.world.compass=-68; step(52); assert(s.solved);
    start(22,0);
    s.world.roll=80; step(30); s.world.roll=0; step(1);
    s.world.roll=70; step(60); assert(s.solved);
    start(22,0);
    s.world.roll=-80; step(10);
    tap(20,288); step(35); assert(!s.solved);
}

int main(void)
{
    int layouts[6][4];
    for (int n=4;n<=30;n++) for (int k=0;k<6;k++) {
        start(n,k);
        for (int i=0;i<k;i++) assert(memcmp(layouts[i],s.world.v,sizeof layouts[i]));
        memcpy(layouts[k],s.world.v,sizeof layouts[k]);
        if (n<13) beams();
        else if (n<22) wheels();
        else stacks();
        step(90);
        if (!s.solved) fprintf(stderr,"Failed force %d variant %d\n",n,k);
        assert(s.solved);
        render("done");
        start(n,k);
        drag(18,115,479); drag(462,351,0); drag(240,240,0); drag(240,210,479);
        step(30); render("bounds");
    }
    sensors();
    puts("Force lab: all 27 challenges x 6 seeds, sensors, bounds and drawing PASS");
}
