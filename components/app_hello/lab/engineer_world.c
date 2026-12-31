// SPDX-License-Identifier: Apache-2.0
#include "world.h"
#include <math.h>
#include <stdlib.h>

// Each activity has exclusive use of the scratchpad below slot 30.
enum { CURSOR=30, LATCH, DWELL, FLASH };
enum { NAVY=RGB(0x30476b), BLUE=RGB(0x487dde), ICE=RGB(0xdaf4fb),
       SEA=RGB(0x19b6e1), VIOLET=RGB(0x8662cb), MIST=RGB(0xe6e9f6) };
static const int dx[]={1,0,-1,0},dy[]={0,1,0,-1};

static void arrow(canvas_t p,int x,int y,int d,int c)
{
    int u=dx[d]*12,v=dy[d]*12;
    line(p,x-u,y-v,x+u,y+v,3,c);
    line(p,x+u,y+v,x+v,y-u,3,c);
    line(p,x+u,y+v,x-v,y+u,3,c);
}

static void button(canvas_t p,int x,int y,int r,int c)
{
    disk(p,x,y+4,r,NAVY);
    disk(p,x,y,r,c);
}

// A closed series path, two parallel branches with a common switch, and a
// pair of two-way switches. Both two-way contacts must select the same wire.
static const int positions[][6]={
    {170,155,290,296}, {205,155,205,270,320,330}, {151,155,280,155,206,270},
    {290,155,170,296}, {150,155,269,270,320,330}
};

static const int *switches(const lab_t *s)
{
    return positions[s->level-1+3*(s->level!=3 && (s->variant&1))];
}

static int lamps(int level,const int *v)
{
    if (level==1) return v[0] && v[1] ? 3 : 0;
    if (level==2) return v[2] ? v[0]+2*v[1] : 0;
    return (v[0]==v[1])+2*v[2];
}

static void light(canvas_t p,int x,int y,bool on)
{
    box(p,x-15,y+11,30,26,6,NAVY);
    disk(p,x,y,30,on ? GOLD : NAVY);
    disk(p,x,y,25,on ? SUN : MIST);
    if (on) lab_star(p,x,y,22);
    else line(p,x-10,y-10,x-13,y-3,4,WHITE);
}

static void circuit(const lab_t *s,canvas_t p)
{
    const int *v=s->world.v,*pos=switches(s);
    int n=lamps(s->level,v);
    int end=s->level==1 ? 296 : 330;
    line(p,48,155,439,155,5,NAVY);
    line(p,439,155,439,end,5,NAVY);
    line(p,439,end,48,end,5,NAVY);
    line(p,48,155,48,end,5,NAVY);
    if (s->level==1) light(p,439,221,n);
    else {
        line(p,97,155,97,270,5,NAVY);
        line(p,97,270,439,270,5,NAVY);
        light(p,372,155,n&1); light(p,372,270,n&2);
    }
    if (s->level==3) {
        box(p,151,142,130,24,0,CREAM);
        for (int i=-1;i<=1;i+=2) line(p,165,155+22*i,266,155+22*i,4,NAVY);
    }
    box(p,39,188,18,18,5,NAVY);
    box(p,21,197,54,95,12,GREEN);
    line(p,38,218,58,218,3,WHITE);
    line(p,48,208,48,228,3,WHITE);
    line(p,38,272,58,272,3,WHITE);
    for (int i=0;i<(s->level==1 ? 2 : 3);i++) {
        int x=pos[i*2],y=pos[i*2+1],sign=s->level==3 && i==1 ? -1 : 1;
        int lift=v[i] ? 0 : -22;
        bool pair=s->level==3 && i<2;
        if (pair) lift=v[i] ? 22 : -22;
        disk(p,x,y,34,ICE);
        if (!pair) disk(p,x+sign*21,y,6,NAVY);
        line(p,x-sign*22,y,x+sign*21,y+lift,5,(pair ? n&1 : v[i]) ? GREEN : CORAL);
        disk(p,x-sign*22,y,8,NAVY);
    }
}

// Bit 0 is up, then clockwise. A lit pipe must have a mating joint at
// every opening. The branching puzzle needs two destinations simultaneously.
static const uint8_t joints[][2][12]={
    {{10,5,10,5},{5,10,5,10}},
    {{3,3,5,6,6,12,0,6},{3,12,5,9,9,3,0,9}},
    {{10,11,5,10,0,12,9,0,0,0,6,5},{10,11,5,10,0,12,6,0,0,0,9,5}}
};
enum { WET=12, OUTLET=13 };

static int pipe_y(int level) { return 150+40*(6-level); }

static void fill(int *v)
{
    int pending=(v[0]&8) ? 1 : 0;
    v[WET]=v[OUTLET]=0;
    while (pending) {
        int i=0;
        while (!(pending&(1<<i))) ++i;
        pending&=~(1<<i);
        v[WET]|=1<<i;
        for (int d=0;d<4;d++) {
            if (!(v[i]&(1<<((d+1)%4)))) continue;
            int x=i%4+dx[d],y=i/4+dy[d],j=4*y+x;
            if (x==4) v[OUTLET]|=1<<y;
            if ((unsigned)x>=4 || (unsigned)y>=3 || (v[WET]&(1<<j))) continue;
            if (v[j]&(1<<((d+3)%4))) pending|=1<<j;
        }
    }
}

static void pipes(const lab_t *s,canvas_t p)
{
    const int *v=s->world.v;
    int row=s->level-4,start=pipe_y(s->level);
    line(p,45,start,79,start,10,SEA);
    box(p,18,start-36,47,72,11,NAVY);
    box(p,23,start-18,37,49,7,SEA);
    for (int i=0;i<12;i++) if (v[i]) {
        int x=120+i%4*80,y=start+i/4*80;
        int c=v[WET]&(1<<i) ? SEA : STONE;
        disk(p,x,y,37,WHITE);
        for (int d=0;d<4;d++) if (v[i]&(1<<((d+1)%4)))
            line(p,x,y,x+40*dx[d],y+40*dy[d],10,c);
        disk(p,x,y,15,c);
        disk(p,x,y,7,WHITE);
    }
    for (int i=0;i<=row;i++) if (i==row || (row==2 && !i)) {
        int y=start+i*80;
        line(p,400,y,436,y,10,NAVY);
        disk(p,436,y,26,v[OUTLET]&(1<<i) ? GREEN : BLUE);
        lab_star(p,436,y,20);
    }
}

// A short program can also be run in chunks. On a blocked step the robot
// stays on the last good square and the remaining commands are cleared.
typedef struct { int start,goal,walls,prizes; } map_t;
static const map_t maps[]={
    {0,7,6,0},
    {10,4,1+(1<<7)+(1<<11),1<<1},
    {4,14,(1<<2)+(1<<9),1+(1<<10)},
    {4,7,12,0},
    {14,0,(1<<4)+(1<<7)+(1<<13),1<<3},
    {0,10,(1<<2)+(1<<5),(1<<4)+(1<<14)}
};
static const map_t *board(const lab_t *s) { return &maps[s->level-7+3*(s->variant&1)]; }
enum { ROBOT=0, PRIZES, LENGTH, RUN, TIMER, COMMANDS };
static int cell_x(int i) { return 96+i%5*72; }
static int cell_y(int i) { return 135+i/5*61; }

static int move_to(const map_t *m,int i,int d)
{
    int x=i%5+dx[d],y=i/5+dy[d],j=5*y+x;
    return (unsigned)x>=5 || (unsigned)y>=3 || (m->walls&(1<<j)) ? i : j;
}

static void robot_command(int *v,int key)
{
    if (v[RUN]) return;
    if (key<4 && v[LENGTH]<12) v[COMMANDS+v[LENGTH]++]=key;
    if (key==4 && v[LENGTH]) --v[LENGTH];
    if (key==5 && v[LENGTH]) v[RUN]=1;
}

static bool robot_step(lab_t *s)
{
    int *v=s->world.v;
    const map_t *m=board(s);
    if (v[RUN] && ++v[TIMER]>=23) {
        v[TIMER]=0;
        int to=move_to(m,v[ROBOT],v[COMMANDS+v[RUN]-1]);
        if (to==v[ROBOT]) v[FLASH]=50;
        v[ROBOT]=to;
        v[PRIZES]&=~(1<<to);
        if (++v[RUN]>v[LENGTH] || v[FLASH]) v[RUN]=v[LENGTH]=0;
    }
    return !v[RUN] && !v[PRIZES] && v[ROBOT]==m->goal;
}

static void robot(const lab_t *s,canvas_t p)
{
    const int *v=s->world.v;
    const map_t *m=board(s);
    for (int i=0;i<15;i++) {
        int x=cell_x(i),y=cell_y(i);
        box(p,x-34,y-28,68,56,13,m->walls&(1<<i) ? NAVY : WHITE);
        if (v[PRIZES]&(1<<i)) { disk(p,x,y,22,SUN); lab_star(p,x,y,18); }
        if (m->goal==i) { disk(p,x,y,24,GREEN); disk(p,x,y,13,WHITE); }
    }
    int a=v[ROBOT];
    for (int i=v[RUN] ? v[RUN]-1 : 0;i<v[LENGTH];i++) {
        int b=move_to(m,a,v[COMMANDS+i]);
        line(p,cell_x(a),cell_y(a),cell_x(b),cell_y(b),5,b==a ? CORAL : MINT);
        a=b;
    }
    int x=cell_x(v[ROBOT]),y=cell_y(v[ROBOT]);
    box(p,x-25,y-19,50,42,12,v[FLASH] ? CORAL : VIOLET);
    line(p,x,y-19,x,y-25,3,NAVY);
    for (int i=-1;i<=1;i+=2) disk(p,x+i*10,y-1,5,WHITE);
    for (int i=0;i<4;i++) {
        button(p,130+i*79,329,29,BLUE);
        arrow(p,130+i*79,329,i,WHITE);
    }
    button(p,42,329,29,CORAL);
    line(p,31,329,53,329,4,WHITE);
    button(p,449,329,29,GREEN);
    for (int i=0;i<22;i++) line(p,440+i,316+i/2,440+i,342-i/2,1,WHITE);
}

// A magnet at each end of the rail. Force falls off with distance and acts
// away from like poles. Rolling resistance brings the trolley to rest.
enum { STOP=0, FIELD=1 };
static bool repel(const lab_t *s) { return s->level==11 || (s->level==12 && s->world.v[STOP]==1); }

static int destination(const lab_t *s)
{
    static const int stops[][3]={{353},{127,353},{240,353,127}};
    int x=stops[s->level-10][s->world.v[STOP]];
    return s->variant&1 ? 480-x : x;
}

static bool magnet_step(lab_t *s)
{
    world_t *w=&s->world;
    int side=s->held ? w->v[FIELD] : abs(w->roll)>24 ? (w->roll<0 ? -1 : 1) : 0;
    float x=w->f[0],v=w->f[1];
    if (side) {
        float distance=195-(x-240)*side;
        v+=(repel(s) ? -1 : 1)*side*13.f/(1+distance*distance/50000);
    }
    v*=side ? .948f : .9f;
    x+=.01f*v;
    if (x<108 || x>372) { x=x<108 ? 108 : 372; v=0; }
    w->f[0]=x; w->f[1]=v;
    if (side || fabsf(x-destination(s))>24 || fabsf(v)>10) return false;
    if (w->v[STOP]==s->level-10) return true;
    ++w->v[STOP];
    return false;
}

static void magnets(const lab_t *s,canvas_t p)
{
    int goal=destination(s),x=(int)s->world.f[0];
    disk(p,goal,137,27,GOLD);
    lab_star(p,goal,137,23);
    for (int i=0;i<s->level-9;i++) disk(p,240+38*i-19*(s->level-10),323,13,
                                        i<s->world.v[STOP] ? GREEN : WHITE);
    line(p,95,247,385,247,6,NAVY);
    line(p,goal-25,247,goal+25,247,6,GOLD);
    for (int k=-1;k<=1;k+=2) {
        int m=240+k*195;
        int c=k<0 ? BLUE : CORAL;
        box(p,m-31,169,62,82,14,c);
        box(p,x+18*k-19,190,38,41,7,(k<0)==repel(s) ? BLUE : CORAL);
        disk(p,x+19*k,235,10,NAVY);
        arrow(p,m,210,repel(s)==(k<0) ? 0 : 2,WHITE);
    }
}

// Alternating pairs, repeating triples and mirror symmetry. The form and
// color always change together so color recognition is never required.
static int shape(const lab_t *s,int i)
{
    if (s->level==13) i%=2;
    if (s->level==15 && i>=3) i=5-i;
    return (i+s->variant)%3;
}

static void symbol(canvas_t p,int x,int y,int k)
{
    if (!k) disk(p,x,y,21,CORAL);
    else if (k==1) box(p,x-19,y-19,38,38,5,BLUE);
    else for (int i=-22;i<=22;i++)
        line(p,x-22+abs(i),y+i,x+22-abs(i),y+i,1,GREEN);
}

static void patterns(const lab_t *s,canvas_t p)
{
    int n=s->level==14 ? 7 : 6;
    line(p,32,188,448,188,8,NAVY);
    if (s->level==15) line(p,240,124,240,251,3,VIOLET);
    for (int i=0;i<n;i++) {
        int x=240+(2*i+1-n)*32;
        int k=s->world.v[0];
        if (i==k) disk(p,x,188,32,s->world.v[FLASH] ? CORAL : SUN);
        disk(p,x,188,27,WHITE);
        if (i<k) symbol(p,x,188,shape(s,i));
        else disk(p,x,188,6,MIST);
    }
    for (int i=0;i<3;i++) {
        button(p,110+i*130,305,43,WHITE);
        symbol(p,110+i*130,305,i);
    }
}

static void activate(lab_t *s,int key)
{
    int *v=s->world.v;
    if (s->level<=3) v[key]^=1;
    else if (s->level<=6) { v[key]=((v[key]<<1)|(v[key]>>3))&15; fill(v); }
    else if (s->level<=9) robot_command(v,key);
    else if (s->level<=12) v[FIELD]=key;
    else if (v[0]==(s->level==14 ? 7 : 6)) return;
    else if (key==shape(s,v[0])) { ++v[0]; v[FLASH]=0; }
    else v[FLASH]=35;
}

void engineer_init(lab_t *s)
{
    int *v=s->world.v;
    int n=s->level;
    if (n<1 || n>15) return;
    if (n==3) v[s->variant&1]=1;
    if (n>=4 && n<=6) {
        for (int i=0;i<12;i++) v[i]=joints[n-4][s->variant&1][i];
        fill(v);
    }
    if (n>=7 && n<=9) {
        v[ROBOT]=board(s)->start;
        v[PRIZES]=board(s)->prizes;
    }
    if (n>=10 && n<=12) s->world.f[0]=n==12 ? (s->variant&1 ? 353 : 127) : 240;
    if (n>=13) v[0]=n==15 ? 3 : 4;
}

void engineer_touch(lab_t *s,int x,int y,world_event_t event)
{
    int n=s->level;
    if (n<1 || n>15 || s->solved || (unsigned)x>=480 || (unsigned)y>=480) return;
    if (event!=WORLD_DOWN && (n<10 || n>12)) return;
    if (n<=3) {
        const int *pos=switches(s);
        for (int i=0;i<(n==1 ? 2 : 3);i++) {
            if (abs(x-pos[2*i])>=48 || abs(y-pos[2*i+1])>=46) continue;
            activate(s,i);
            break;
        }
    } else if (n<=6) {
        int row=y-pipe_y(n)+40;
        if (x>=80 && x<400 && row>=0 && row<240) activate(s,(x-80)/80+4*(row/80));
    } else if (n<=9) {
        if (abs(y-329)<40) activate(s,x<90 ? 4 : x>=406 ? 5 : (x-90)/79);
    } else if (n<=12) {
        int k=event==WORLD_UP || abs(y-210)>74 ? 0 : x<95 ? -1 : x>385 ? 1 : 0;
        activate(s,k);
    } else if (abs(y-305)<58 && x>=45 && x<435) activate(s,(x-45)/130);
}

static void motion(lab_t *s)
{
    world_t *w=&s->world;
    int *v=w->v;
    if (abs(w->pitch)<24 && abs(w->roll)<24 && abs(w->turn)<24 && !w->pulse) v[LATCH]=0;
    if (s->held || v[LATCH]) return;
    int d=abs(w->roll)>52 ? (w->roll>0 ? 0 : 2) : abs(w->pitch)>52 ? (w->pitch>0 ? 1 : 3) : -1;
    if (d<0 && !w->pulse && abs(w->turn)<50) return;
    v[LATCH]=1;
    if (s->level<=3) activate(s,d==2 ? 0 : d==0 || s->level==1 ? 1 : 2);
    else if (s->level<=6) {
        if (d<0) activate(s,v[CURSOR]);
        else {
            int next=v[CURSOR];
            do next=(next+12+dx[d]+4*dy[d])%12; while (!v[next]);
            v[CURSOR]=next;
        }
    } else if (s->level<=9) activate(s,d>=0 ? d : w->pulse ? 5 : 4);
    else if (s->level>=13) activate(s,d==2 ? 0 : d==0 ? 2 : 1);
}

void engineer_step(lab_t *s)
{
    int n=s->level,*v=s->world.v;
    if (n<1 || n>15 || s->solved) return;
    if (v[FLASH]) --v[FLASH];
    motion(s);
    bool done=n<=3 ? lamps(n,v)==3 : n<=6 ? v[OUTLET]==(n==4 ? 1 : n==5 ? 2 : 5)
              : n<=9 ? robot_step(s) : n<=12 ? magnet_step(s) : v[0]==(n==14 ? 7 : 6);
    if (!done) v[DWELL]=0;
    else if (++v[DWELL]>=15) s->solved=true;
    if (s->family.enabled && !done && !v[RUN] && !v[FLASH]) s->active=false;
}

void engineer_draw(const lab_t *s,canvas_t p)
{
    int n=s->level;
    if (n<1 || n>15) return;
    box(p,0,0,480,480,0,n<=3 ? CREAM : n<=6 ? ICE : n<=9 ? MIST : n<=12 ? SOFT : CREAM);
    if (n<=3) circuit(s,p);
    else if (n<=6) {
        int i=s->world.v[CURSOR];
        disk(p,120+i%4*80,pipe_y(n)+i/4*80,40,SUN);
        pipes(s,p);
    } else if (n<=9) robot(s,p);
    else if (n<=12) magnets(s,p);
    else patterns(s,p);
}
