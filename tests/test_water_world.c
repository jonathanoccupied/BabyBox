// SPDX-License-Identifier: Apache-2.0
// Native interaction sequences are deliberately independent of the level tables.
#include "world.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static lab_t game;
static uint16_t frame[480*480];
static unsigned fingerprints[27];

const uint8_t *port_pictures(size_t *size) { *size=0; return NULL; }

static void step(int count)
{
    while (count-- && !game.solved) {
        game.world.ticks++;
        water_step(&game);
        game.world.pulse=false;
    }
}

static void touch(int x,int y,int u,int v)
{
    game.held=true;
    game.origin_x=game.last_x=x;
    game.origin_y=game.last_y=y;
    water_touch(&game,x,y,WORLD_DOWN);
    game.last_x=u; game.last_y=v;
    water_touch(&game,u,v,WORLD_MOVE);
    water_draw(&game,frame);
    game.held=false;
    water_touch(&game,u,v,WORLD_UP);
}

static void tap(int x,int y) { touch(x,y,x,y); }

static void capture(const char *state)
{
    water_draw(&game,frame);
    if (game.variant || !getenv("LAB_CAPTURE")) return;
    char name[96];
    snprintf(name,sizeof name,"build-tests/water-%d-%s.rgb565",game.level,state);
    FILE *out=fopen(name,"wb");
    assert(out && fwrite(frame,1,sizeof frame,out)==sizeof frame && !fclose(out));
}

static void open_level(int level,unsigned variant)
{
    game=(lab_t){.page=LAB_WATER,.level=level,.variant=variant};
    water_init(&game);
    step(100);
    assert(!game.solved);
}

static void check_crates(int n,unsigned variant)
{
    // Destination per box in the original shelf order. 0 means leave ashore.
    static const char *solutions[]={"11","101","1100","12","221","0211","112","1002","1221"};
    int size=(int)strlen(solutions[n]);
    for (int i=0;i<size;i++) {
        int slot=(i+(int)variant)%size;
        int x=(2*slot+1)*240/size;
        int dest=solutions[n][i]-'0';
        if (n>=3 && dest && (variant&1)) dest=3-dest;
        if (dest) touch(x,143,dest==1 ? 128 : 352,265);
        else touch(x,143,x,112);
        step(75);
        if (game.solved) return;
    }
    step(100);
}

static void check_tanks(int n,unsigned variant)
{
    static const char *solutions[]={"0","00","00","0011","00001","0011","000001","0001111","10110101"};
    int total=game.world.v[0]+game.world.v[1]+game.world.v[2];
    for (const char *p=solutions[n];*p;p++) {
        int i=(*p-'0')^(variant&1);
        tap(n<3 ? 240 : 160+160*i,300);
        step(75);
        assert(total==game.world.v[0]+game.world.v[1]+game.world.v[2]);
    }
}

static void check_sailing(int n,unsigned variant)
{
    // A..O are three rows of five buoys. Some intermediate waypoints avoid reefs.
    static const char *path[]={"HJ","ME","BIO","BCDEJ","ADEO","FLNOE",
                               "MCDEOMKA","LMCMNOE","ABDEONLKABEJ"};
    for (const char *p=(!n && (variant&1)) ? "HF" : path[n];*p;p++) {
        int point=*p-'A';
        int x=58+91*(point%5);
        int y=229+(variant&1 ? -1 : 1)*84*(point/5-1);
        tap(x,y);
        step(290);
        if (game.solved) return;
    }
}

static void play(int level,unsigned variant)
{
    open_level(level,variant);
    capture("start");
    if (!variant) {
        unsigned sum=0;
        for (int i=480*100;i<480*360;i++) sum=31*sum+frame[i];
        for (int j=4;j<level;j++) assert(sum!=fingerprints[j-4]);
        fingerprints[level-4]=sum;
    }
    if (level<13) check_crates(level-4,variant);
    else if (level<22) check_tanks(level-13,variant);
    else check_sailing(level-22,variant);
    capture("solved");
    if (!game.solved) fprintf(stderr,"Unsolved stage %d seed %u\n",level,variant);
    assert(game.solved);
}

static void sensor_tests(void)
{
    open_level(4,0);
    game.world.roll=85; step(75);
    assert(!game.solved);
    game.world.roll=0; step(3);
    game.world.roll=70; step(120);
    assert(game.solved);
    open_level(13,0);
    game.world.roll=-80; step(110);
    assert(game.solved);
    open_level(22,0);
    game.world.roll=85; step(270);
    game.world.roll=0; step(60);
    assert(game.solved);
}

static void exploratory_inputs(void)
{
    for (int level=4;level<=30;level++) {
        open_level(level,0);
        for (int i=0;i<28 && !game.solved;i++) {
            touch(rand()%480,101+rand()%259,rand()%480,rand()%480);
            game.world.roll=rand()%201-100;
            game.world.pitch=rand()%201-100;
            game.world.turn=rand()%201-100;
            game.world.pulse=i%4==0;
            step(40);
            water_draw(&game,frame);
            assert(isfinite(game.world.f[0]));
        }
    }
}

static void recovery(void)
{
    open_level(4,0);
    tap(120,143); step(75);
    float deeper=game.world.f[0];
    tap(240,(int)deeper); step(75);
    assert(game.world.f[0]<deeper-8);
    open_level(14,0);
    tap(240,300); step(65);
    touch(353,260,126,261); step(65);
    assert(game.world.v[0]==7 && game.world.v[1]==1);
    open_level(25,0);
    tap(422,229); step(500);
    assert(!game.solved && game.world.f[0]<200);
    check_sailing(3,0);
    assert(game.solved);
}

int main(void)
{
    for (unsigned variant=0;variant<6;variant++)
        for (int level=4;level<=30;level++) play(level,variant);
    sensor_tests();
    recovery();
    exploratory_inputs();
    puts("Water: 27 unique stages × 6 solvable layouts, sensors and drawing PASS");
}
