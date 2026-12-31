// SPDX-License-Identifier: Apache-2.0
#include "world.h"
#include <math.h>
#include <stdlib.h>

enum { X,Y,VX,VY,AIM_X,AIM_Y };
enum { LEFT,TAKEN,STEER,SLIDE,LATCH,FLY,STARS };
enum { BLUE=RGB(0x285488), ICE=RGB(0xbce9fb), GRASS=RGB(0x9be5b3) };
static const char boards[][29]={
    "......." "S..*..E" "......." ".......",
    "S..#..E" "...#..." "...*..." ".......",
    "...*..." ".####.." "S#...#E" "..*..#.",
    "S.#..*." "#.#.##." "..*..#." ".###..E",
    "*..#..E" ".#.#.##" ".#...*." "S..##..",
    "S*..#.." ".##.#*#" ".*#...." "#...##E",
    ".*..#*." ".##...#" "...##.E" "S#..*#.",
    "S.#...*" "#*#.#.#" "....#.." ".*#.#.E",
    ".*#..*." "#...##." "..#..#." "S.#*.#E",
    // Ice: slide to the first obstruction. Shortest solutions 2 to 10 slides.
    ".#.E..#" "...*..." "S...#.#" ".#...#.",
    "#.#.*.E" ".#...S." "......." "......#",
    ".*....." "##.#..." "##S#..E" ".#....#",
    "E..*..." "#...#.." ".#....*" ".S...#.",
    "#S..##." "...*#.#" "....*.." "##...#E",
    "..##..." "....*.#" "E....S." "..#.##*",
    "#..#..." "...*..." "..#.S.*" "..#E#.*",
    "#..#.#." "......*" "S...**E" "..#..#.",
    ".##S#*." "..*..#." "...##.E" ".....*#"
};
static int limit(int v,int lo,int hi) { return v<lo ? lo : v>hi ? hi : v; }
static bool cannon(const lab_t *s) { return s->level>=13 && s->level<=21; }
static int mirror(const lab_t *s,int x) { return s->variant&1 ? 480-x : x; }
static char cell(const lab_t *s,int col,int row)
{
    if ((unsigned)col>=7 || (unsigned)row>=4) return '#';
    if (s->variant&1) col=6-col;
    if (s->variant&2) row=3-row;
    return boards[s->level-(s->level>=22 ? 13 : 4)][col+7*row];
}

void ball_init(lab_t *s)
{
    world_t *w=&s->world;
    if (cannon(s)) {
        w->f[X]=mirror(s,64); w->f[Y]=317;
        w->f[AIM_X]=155; w->f[AIM_Y]=112;
        return;
    }
    for (int i=0;i<28;i++) {
        char item=cell(s,i%7,i/7);
        if (item=='S') {
            w->f[X]=60+i%7*60;
            w->f[Y]=140+i/7*60;
        }
        if (item=='*') {
            w->v[LEFT]|=1<<i;
            ++w->v[STARS];
        }
    }
}

// Accelerate to a finger or down the plane. Resolve each axis independently,
// retaining tangential speed so a child can slide along a wall into a turn.
static void garden(lab_t *s)
{
    world_t *w=&s->world;
    float *f=w->f;
    if (w->roll || w->pitch) w->v[STEER]=s->held;
    for (int a=0;a<2;a++) {
        float error=f[AIM_X+a]-f[a];
        int tilt=a ? w->pitch : w->roll;
        float v=w->v[STEER] ? .81f*f[VX+a]+.013f*error : .972f*f[VX+a]+tilt*.0021f;
        v=fminf(4,fmaxf(-4,v));
        f[a]+=v;
        float u=f[a]+(v>0 ? 15 : -15);
        for (int d=-14;d<=14;d+=28) {
            float other=f[1-a]+d;
            if (cell(s,((int)(a ? other : u)-30)/60,((int)(a ? u : other)-110)/60)=='#' ||
                f[a]<(a ? 125 : 45) || f[a]>(a ? 335 : 435)) {
                f[a]-=v;
                v*=-.2f;
                break;
            }
        }
        f[VX+a]=v;
    }
}

static void slide(lab_t *s,int dx,int dy)
{
    world_t *w=&s->world;
    if (w->v[SLIDE] || (abs(dx)<16 && abs(dy)<16)) return;
    w->v[SLIDE]=abs(dx)>abs(dy) ? (dx>0 ? 1 : -1) : (dy>0 ? 7 : -7);
}

static void ice(lab_t *s)
{
    world_t *w=&s->world;
    int d=w->v[SLIDE];
    if (!d) {
        int lean=abs(w->roll)+abs(w->pitch);
        if (!w->v[LATCH] && lean>48) { slide(s,w->roll,w->pitch); w->v[LATCH]=1; }
        if (lean<25) w->v[LATCH]=0;
        return;
    }
    int x=(int)w->f[X]-60,y=(int)w->f[Y]-140;
    if (!(x%60 || y%60) && cell(s,x/60+d%7,y/60+d/7)=='#') w->v[SLIDE]=0;
    else { w->f[X]+=5*(d%7); w->f[Y]+=5*(d/7); }
}

static void collect(lab_t *s)
{
    world_t *w=&s->world;
    int col=((int)w->f[X]-30)/60,row=((int)w->f[Y]-110)/60;
    float dx=w->f[X]-60-60*col,dy=w->f[Y]-140-60*row;
    if (dx*dx+dy*dy>23*23) return;
    int bit=1<<(col+row*7);
    if (bit&w->v[LEFT]) {
        w->v[LEFT]^=bit;
        int index=0;
        for (int i=0;i<col+7*row;i++) index+=cell(s,i%7,i/7)=='*';
        w->v[TAKEN]|=1<<index;
    }
    if (cell(s,col,row)=='E' && !w->v[LEFT] && !w->v[SLIDE]) s->solved=true;
}

// Columns: target centre, hurdle height, opposing/tail wind, second target,
// third target. A hit changes the next launch rather than teleporting a ball.
typedef struct { int x,y,wall,wind,x2,y2,x3,y3; } shot_t;
static const shot_t shots[]={
    {277,312,0,0,0,0,0,0}, {357,246,0,0,0,0,0,0}, {400,175,0,0,0,0,0,0},
    {380,298,74,0,0,0,0,0}, {310,238,118,0,0,0,0,0},
    {392,300,154,0,0,0,0,0}, {334,205,70,-9,404,295,0,0},
    {396,296,132,12,280,160,0,0}, {301,160,150,-11,410,295,364,214}
};

static shot_t setup(const lab_t *s)
{
    shot_t a=shots[s->level-13];
    int target=s->world.v[TAKEN]-(s->solved ? 1 : 0);
    if (target==1) { a.x=a.x2; a.y=a.y2; }
    if (target==2) { a.x=a.x3; a.y=a.y3; }
    a.x+=(int)(s->variant/2)*10-10;
    return a;
}

// Parameter t in centiseconds. Use exactly the same equation for aim and flight.
static int trajectory(const lab_t *s,shot_t a,int t,int *x,int *y)
{
    const float *f=s->world.f;
    *x=64+(int)(t*(f[AIM_X]*.023f+.0005f*a.wind*t));
    *y=317+(int)(t*(.046f*t-f[AIM_Y]*.027f));
    if (*y<114 || *y>349 || *x>460 || (a.wall && abs(*x-212)<35 && *y>334-a.wall))
        return -1;
    int dx=*x-a.x,dy=*y-a.y;
    int radius=s->level<16 ? 33 : 24;
    return dx*dx+dy*dy<=radius*radius;
}

static void shoot(lab_t *s)
{
    world_t *w=&s->world;
    float *f=w->f;
    if (!w->v[FLY]) {
        if (!s->held) {
            f[AIM_X]=limit(f[AIM_X]+w->roll*.022f+.5f,65,275);
            f[AIM_Y]=limit(f[AIM_Y]-w->pitch*.022f+.5f,40,220);
            if (w->pulse) w->v[FLY]=1;
        }
        return;
    }
    shot_t a=setup(s);
    int x,y,hit=trajectory(s,a,w->v[FLY]++,&x,&y);
    f[X]=mirror(s,x); f[Y]=y;
    if (!hit) return;
    if (hit>0) {
        int n=++w->v[TAKEN];
        s->solved=n==(a.x3 ? 3 : a.x2 ? 2 : 1);
    }
    if (!s->solved) {
        f[X]=mirror(s,64);
        f[Y]=317;
    }
    w->v[FLY]=0;
}

void ball_touch(lab_t *s,int x,int y,world_event_t event)
{
    world_t *w=&s->world;
    if (cannon(s)) {
        if (w->v[FLY]) return;
        w->f[AIM_X]=limit(mirror(s,x)-64,65,275);
        w->f[AIM_Y]=limit(317-y,40,220);
        if (event==WORLD_UP) w->v[FLY]=1;
    } else if (s->level>=22) {
        if (event!=WORLD_UP) return;
        int dx=x-s->origin_x,dy=y-s->origin_y;
        if (abs(dx)+abs(dy)<24) { dx=x-w->f[X]; dy=y-w->f[Y]; }
        slide(s,dx,dy);
    } else {
        w->v[STEER]=1;
        w->f[AIM_X]=limit(x,45,435);
        w->f[AIM_Y]=limit(y,125,335);
    }
}

void ball_step(lab_t *s)
{
    if (cannon(s)) { shoot(s); return; }
    if (s->level>=22) ice(s);
    else garden(s);
    collect(s);
}

static void field(const lab_t *s,canvas_t p)
{
    bool frozen=s->level>=22;
    int edge=frozen ? BLUE : RGB(0x23877a);
    box(p,20,101,440,258,20,edge);
    box(p,30,110,420,240,11,frozen ? ICE : RGB(0xfff3cf));
    for (int i=0;i<28;i++) {
        int x=60+i%7*60,y=140+i/7*60;
        char c=cell(s,i%7,i/7);
        if (c=='#') {
            box(p,x-30,y-30,60,60,10,edge);
            box(p,x-26,y-28,52,47,9,frozen ? RGB(0x5ea1ee) : MINT);
            line(p,x-16,y-18,x+10,y-18,3,frozen ? ICE : GRASS);
        } else if (c=='E') {
            disk(p,x,y,25,WHITE);
            disk(p,x,y,21,s->world.v[LEFT] ? STONE : GREEN);
            disk(p,x,y,13,INK);
        } else if (s->world.v[LEFT]&(1<<i)) {
            disk(p,x,y+2,19,GOLD); disk(p,x,y,17,SUN); lab_star(p,x,y,14);
        } else if (frozen) {
            line(p,x-9,y+7,x+5,y-7,2,WHITE);
            line(p,x+4,y+7,x+11,y,1,WHITE);
        } else disk(p,x,y,3,GUIDE);
    }
}

static void flight(const lab_t *s,canvas_t p)
{
    shot_t a=setup(s);
    box(p,0,342,480,138,0,GRASS);
    int base=mirror(s,64);
    box(p,base-34,319,68,30,12,BLUE);
    disk(p,base,337,9,INK); disk(p,base,337,4,WHITE);
    if (a.wall) {
        int post=mirror(s,212);
        box(p,post-11,356-a.wall,22,a.wall,7,BLUE);
        box(p,post-19,350-a.wall,38,15,6,WHITE);
    }
    if (a.wind) {
        int d=(s->variant&1 ? -1 : 1)*(a.wind>0 ? 1 : -1);
        for (int j=-1;j<=1;j++) {
            int x=240+j*34+d*(int)(s->world.ticks%20);
            for (int i=-1;i<=1;i+=2) line(p,x,117,x-12*d,117+9*i,3,BLUE);
        }
    }
    int x=mirror(s,a.x);
    for (int i=0;i<4;i++) disk(p,x,a.y,31-8*i,i%2 ? WHITE : CORAL);
    if (s->solved || s->world.v[FLY]) return;
    for (int t=1;t<160;t++) {
        int cx,cy,hit=trajectory(s,a,t,&cx,&cy);
        if (t%5==1 && hit>=0) disk(p,mirror(s,cx),cy,4,WHITE);
        if (hit) { if (hit>0) lab_star(p,x,a.y,22); break; }
    }
}

void ball_draw(const lab_t *s,canvas_t p)
{
    box(p,0,0,480,480,0,cannon(s) ? RGB(0x97dcfa) : s->level>=22 ? RGB(0xe8f7ff) : GRASS);
    if (cannon(s)) flight(s,p);
    else field(s,p);
    lab_ball(p,(int)s->world.f[X],(int)s->world.f[Y],41);
}
