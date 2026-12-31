// SPDX-License-Identifier: Apache-2.0
#include "world.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>

static uint16_t frame[480*480];
const uint8_t *port_pictures(size_t *size) { *size=0; return NULL; }
static void stroke(lab_t *s,int x,int y)
{
    s->held=true;
    s->origin_x=s->last_x=x;
    s->origin_y=s->last_y=y;
    ball_touch(s,x,y,WORLD_DOWN);
    ball_touch(s,x,y,WORLD_MOVE);
    s->held=false;
    ball_touch(s,x,y,WORLD_UP);
    for (int t=0;t<160 && !s->solved;t++) {
        ++s->world.ticks;
        ball_step(s);
    }
}

// Search actual game states after each gesture. A route is valid only if the
// marble can travel it with the same friction and collision tests as on board.
static void route(lab_t start)
{
    typedef struct { lab_t s; int steps; } node_t;
    static node_t q[225];
    bool seen[28][8]={0};
    int count=1;
    q[0]=(node_t){start,0};
    for (int i=0;i<count;i++) {
        for (int k=0;k<4;k++) {
            lab_t s=q[i].s;
            int x=lroundf(s.world.f[0]),y=lroundf(s.world.f[1]);
            stroke(&s,x+(k==0 ? 60 : k==1 ? -60 : 0),y+(k==2 ? 60 : k==3 ? -60 : 0));
            if (s.solved) {
                if (s.level>=22) assert(q[i].steps+1==s.level-20);
                ball_draw(&s,frame);
                return;
            }
            int a=lroundf((s.world.f[0]-60)/60),b=lroundf((s.world.f[1]-140)/60);
            assert(a>=0 && a<7 && b>=0 && b<4);
            int mask=s.world.v[1];
            if (seen[a+7*b][mask]) continue;
            seen[a+7*b][mask]=true;
            assert(count<225);
            q[count++]=(node_t){s,q[i].steps+1};
        }
    }
    fprintf(stderr,"No route at %d/%u\n",start.level,start.variant);
    assert(0);
}

static void launch(lab_t s)
{
    for (int n=0;n<3 && !s.solved;n++) {
        int before=s.world.v[1];
        for (int x=115;x<=365 && s.world.v[1]==before;x+=5)
            for (int y=105;y<=318 && s.world.v[1]==before;y+=5) {
                lab_t trial=s;
                stroke(&trial,x,y);
                if (trial.world.v[1]!=before) s=trial;
            }
        if (s.world.v[1]==before) fprintf(stderr,"No shot at %d/%u\n",s.level,s.variant);
        assert(s.world.v[1]!=before);
    }
    assert(s.solved);
    ball_draw(&s,frame);
    int target=0;
    for (int y=101;y<350;y++) for (int x=30;x<450;x++)
        target+=frame[y*480+x]==CORAL;
    assert(target>650); // The last bullseye stays visible behind the marble.
}

int main(void)
{
    for (int level=4;level<=30;level++) for (unsigned v=0;v<6;v++) {
        lab_t s={.page=LAB_BALL,.level=level,.variant=v};
        ball_init(&s);
        ball_draw(&s,frame);
        assert(!s.solved);
        if (level>=13 && level<=21) launch(s);
        else route(s);
        s.world.roll=80; s.world.pitch=-50; s.world.turn=50;
        for (int t=0;t<180;t++) {
            s.world.pulse=t==50;
            s.world.ticks++;
            ball_step(&s);
            if (t==51) ball_draw(&s,frame);
        }
    }
    lab_t wall={.level=18,.variant=2};
    ball_init(&wall);
    stroke(&wall,204,127);
    assert(!wall.solved); // Grazed the wall with the bottom of the sphere.
    puts("27 ball stages × 6 seeds solved by touch. Ice routes take 2–10 slides.");
}
