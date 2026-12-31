// SPDX-License-Identifier: Apache-2.0
#include "lab/world.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static lab_t scene;
static uint16_t pixels[480*480];

const uint8_t *port_pictures(size_t *bytes)
{
    *bytes=0;
    return NULL;
}

static void start(int stage,int variant)
{
    scene=(lab_t){.page=LAB_SHADOW,.level=stage,.variant=variant};
    light_init(&scene);
    for (int i=0;i<100;i++) {
        scene.world.ticks++;
        light_step(&scene);
    }
    assert(!scene.solved);
}

static void touch(int x,int y)
{
    scene.held=true;
    scene.origin_x=scene.last_x=x;
    scene.origin_y=scene.last_y=y;
    light_touch(&scene,x,y,WORLD_DOWN);
    light_touch(&scene,x,y,WORLD_MOVE);
    scene.held=false;
    light_touch(&scene,x,y,WORLD_UP);
}

static void render(const char *tag)
{
    light_draw(&scene,pixels);
    unsigned contrast=0;
    for (int i=100*480;i<360*480;i++) contrast+=pixels[i]!=pixels[0];
    assert(contrast>3000);
    if (!getenv("LAB_CAPTURE") || scene.variant) return;
    char path[120];
    snprintf(path,sizeof path,"build-tests/light-%02d-%s.rgb565",scene.level,tag);
    FILE *out=fopen(path,"wb");
    assert(out && fwrite(pixels,1,sizeof pixels,out)==sizeof pixels && !fclose(out));
}

static void solve_color(int stage,int variant)
{
    // Each recipe names the observed result, in additive RGB bit order.
    static const int expected[][5]={
        {1},{3},{7},{6},{1},{2,4},{1,3,6},{3,5,1,4},{6,1,5,3,4}
    };
    int row=(stage-4)/9*3+(stage-4)%3;
    unsigned current=(stage>=13 && stage<=15) || stage==23 ? 7 : 0;
    for (int k=0;k<5 && expected[row][k];k++) {
        unsigned color=expected[row][k],n=variant%3;
        color=((color<<n)|(color>>(3-n)))&7;
        for (int i=0;i<3;i++) if ((current^color)&(1<<i)) touch(88+i*152,310);
        current=color;
        if (k<4 && expected[row][k+1]) assert(!scene.solved);
    }
}

static void solve_projection(int stage,int variant)
{
    int sign=variant%2 ? -1 : 1;
    int shift=(variant/2-1)*6;
    switch (stage) {
    case 7: touch(50,230-30*sign); break;
    case 8: touch(270,230); break;
    case 9: touch(231,230); touch(50,230+32*sign); break;
    case 16: touch(124,230+35*sign); break;
    case 17: touch(90,230-26*sign); break;
    case 18: touch(154,230); touch(240,230+19*sign); break;
    case 25: touch(236,230-34*sign+shift/2); break;
    case 26: touch(216,230-15*sign+shift/2); break;
    case 27: touch(211,230+shift/2); break;
    default: assert(false);
    }
}

static void solve_mirror(int stage,int variant)
{
    // Follow the light from source to flower, including any waypoint beads.
    static const int mirrors[][9]={
        {7,-1},{6,11,-1},{1,11,13,-1},
        {5,0,3,8,-1},{0,10,14,4,-1},{11,1,3,13,-1},
        {0,5,12,-1},{1,6,13,3,-1},{0,5,8,3,11,1,2,12,-1}
    };
    int puzzle=(stage-10)/9*3+(stage-10)%3;
    for (int j=0;mirrors[puzzle][j]>=0;j++) {
        int cell=mirrors[puzzle][j],row=cell/5;
        if (j && j%3==variant/2 && variant/2) continue;
        int y=150+(variant%2 ? 2-row : row)*80;
        touch(128+cell%5*76,y);
    }
}

static void motion(int roll,int pitch,int turn,int frames)
{
    scene.world.roll=roll;
    scene.world.pitch=pitch;
    scene.world.turn=turn;
    for (int i=0;i<frames;i++) {
        scene.world.ticks++;
        light_step(&scene);
    }
}

static void check_motion(void)
{
    start(4,0);
    scene.world.pulse=true;
    motion(0,0,0,1);
    assert(scene.solved);
    start(10,0);
    motion(0,0,80,1);
    assert(scene.solved);
    for (int stage=4;stage<=30;stage++) {
        start(stage,1);
        motion(95,-90,0,200);
        motion(0,0,0,5);
        motion(-90,85,0,200);
        motion(0,0,-80,1);
        light_draw(&scene,pixels);
        touch(479,479);
        touch(0,0);
        light_draw(&scene,pixels);
    }
}

int main(void)
{
    for (int variant=0;variant<6;variant++) for (int stage=4;stage<=30;stage++) {
        start(stage,variant);
        render("start");
        switch ((stage-4)/3%3) {
        case 0: solve_color(stage,variant); break;
        case 1: solve_projection(stage,variant); break;
        case 2: solve_mirror(stage,variant); break;
        }
        if (!scene.solved) fprintf(stderr,"light stage %d variant %d\n",stage,variant);
        assert(scene.solved);
        render("finish");
    }
    check_motion();
    puts("Light laboratory 27 puzzles, six variations, gestures and input bounds PASS");
    return 0;
}
