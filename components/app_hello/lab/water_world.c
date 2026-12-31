// SPDX-License-Identifier: Apache-2.0
#include "world.h"
#include <math.h>
#include <stdlib.h>

// Each of the three activities owns the shared scratchpad for its lifetime.
// All animation and motion is evaluated in the same 10 ms solver on the host.
enum { SKY=RGB(0xd9f8f7), AQUA=RGB(0x56d2e7), BLUE=RGB(0x34b3df), SEA=RGB(0x217699),
       DEEP=RGB(0x165573), PEACH=RGB(0xff8362), MANGO=RGB(0xffbc25), LEAF=RGB(0x15af91),
       LATCH=35, SETTLED=36 };

static int clamp(int n,int a,int b) { return n<a ? a : n>b ? b : n; }

// Each tilt crosses the threshold once. Returning to neutral rearms it.
static int gesture(const lab_t *s)
{
    const world_t *w=&s->world;
    if (s->held || w->v[LATCH]) return 0;
    if (abs(w->roll)>52) return w->roll<0 ? -1 : 1;
    return abs(w->pitch)>52 || w->pulse ? 2 : 0;
}

static void arrow(canvas_t p,int x,int y,int dx,int dy,int color)
{
    line(p,x-dx,y-dy,x+dx,y+dy,3,color);
    line(p,x+dx,y+dy,x-dy,y+dx,3,color);
    line(p,x+dx,y+dy,x+dy,y-dx,3,color);
}

// First, find the right draft. Then distribute cargo over two hulls. The
// wider pontoon displaces twice the water per pixel of immersion.
typedef struct { uint8_t mass[4],loaded[4],goal[2]; } freight_t;
static const freight_t freight[]={
    {{1,1},     {0},       {2}},
    {{1,2,3},   {0},       {4}},
    {{1,2,2,3}, {1,1,1,1}, {3}},
    {{1,1},     {0},       {1,1}},
    {{2,2,1},   {0},       {1,4}},
    {{1,2,3,2}, {1,1,2,2}, {5,2}},
    {{1,1,4},   {0},       {2,4}},
    {{3,1,1,2}, {2,2,1,1}, {3,2}},
    {{1,2,3,3}, {2,1,0,2}, {4,5}},
};
enum { MASS=0, ON=4, LOAD=8, BEAM=10, BOXES=12, SELECTED=13, PICKED=14 };

static int cargo(const int *v,int i)
{
    int sum=0;
    for (int j=0;j<v[BOXES];j++) if (v[ON+j]==i+1) sum+=v[MASS+j];
    return sum;
}

static int deck(const int *v,int i,int load)
{
    return 217+clamp(load*12/v[BEAM+i],0,92);
}

static int hull_x(const int *v,int i) { return v[BEAM+1] ? 128+224*i : 240; }

static int radius(const int *v,int i)
{
    return !v[BEAM+1] ? 120 : v[BEAM+i]==2 ? 90 : v[BEAM+1-i]==2 ? 48 : 72;
}

static int aboard(const int *v,int i)
{
    int n=0;
    for (int j=0;j<v[BOXES];j++) n+=v[ON+j]==i+1;
    return n;
}

static void boat_init(lab_t *s)
{
    const freight_t *f=&freight[s->level-4];
    int *v=s->world.v;
    int mirror=s->level>=7 && (s->variant&1u);
    while (v[BOXES]<4 && f->mass[v[BOXES]]) ++v[BOXES];
    for (int j=0;j<v[BOXES];j++) {
        int k=(j+s->variant)%v[BOXES],side=f->loaded[j];
        int extra=(s->level==4 || s->level==7) && !j && (s->variant&1);
        v[MASS+k]=f->mass[j]+extra;
        v[LOAD+mirror]+=extra;
        v[ON+k]=side && mirror ? 3-side : side;
    }
    for (int i=0;i<2 && f->goal[i];i++) {
        int k=i^mirror;
        v[LOAD+k]+=f->goal[i];
        v[BEAM+k]=1+(i==1 && s->level>=10);
        s->world.f[k]=deck(v,k,cargo(v,k));
    }
}

// A tap unloads a crate. A drag transfers it directly between boats.
static void boat_touch(lab_t *s,int x,int y,world_event_t e)
{
    int *v=s->world.v;
    if (e==WORLD_DOWN) {
        v[PICKED]=0;
        if (y<=188) v[PICKED]=1+x*v[BOXES]/480;
        else {
            int side=v[BEAM+1] && x>=240;
            int n=aboard(v,side),r=radius(v,side),offset=x-hull_x(v,side);
            if (n && abs(offset)<r+20) {
                int size=clamp((r-3)/n,10,18);
                int index=clamp((offset+size*n)/(2*size),0,n-1);
                for (int i=0;i<v[BOXES];i++)
                    if (v[ON+i]==side+1 && index--==0) v[PICKED]=i+1;
            }
        }
        if (v[PICKED]) v[SELECTED]=v[PICKED]-1;
    }
    if (e!=WORLD_UP || !v[PICKED]) return;
    int *place=v+ON+v[SELECTED];
    if (s->origin_y>188 && abs(s->origin_x-x)<20 && abs(s->origin_y-y)<20) *place=0;
    else if (y>188) *place=1+(v[BEAM+1] && x>=240);
    else if (*place || s->origin_y>188 || y<118) *place=0;
    else *place=1+(v[BEAM+1] && x>=240);
    v[PICKED]=0;
}

static bool boat_step(world_t *w,int action)
{
    int *v=w->v;
    if (action) {
        int *side=v+ON+v[SELECTED];
        int dest=1+(action>0 && v[BEAM+1]);
        if (action!=2) *side=*side==dest ? 0 : dest;
        v[SELECTED]=(v[SELECTED]+1)%v[BOXES];
    }
    bool match=true;
    for (int i=0;i<2 && v[BEAM+i];i++) {
        int mass=cargo(v,i);
        float error=deck(v,i,mass)-w->f[i];
        w->f[i+2]=.88f*w->f[i+2]+.015f*error;
        w->f[i]+=w->f[i+2];
        if (mass!=v[LOAD+i] || fabsf(error)>1) match=false;
    }
    return match;
}

static void crate(canvas_t p,int x,int y,int r,int weight)
{
    static const int tint[]={0,PEACH,MANGO,LEAF,RGB(0x9071d8)};
    box(p,x-r,y-r,2*r,2*r,6,DEEP);
    box(p,x-r,y-r,2*r,2*r-4,6,tint[weight]);
    int d=r/3;
    for (int j=0;j<weight;j++) {
        int dx=weight==1 || (weight==3 && !j) ? 0 : j%2 ? d : -d;
        int dy=weight<3 ? 0 : j<weight/2 ? -d : d;
        disk(p,x+dx,y+dy-2,r/5,WHITE);
    }
}

static void boat_draw(const world_t *w,canvas_t p,int i)
{
    const int *v=w->v;
    int x=hull_x(v,i),y=(int)(w->f[i]+.5f);
    int r=radius(v,i);
    int goal=deck(v,i,v[LOAD+i])+8;
    int color=cargo(v,i)==v[LOAD+i] ? GREEN : RGB(0xbd3157);
    int post=x+(i ? 1 : -1)*(r+20);
    line(p,post,202,post,343,4,WHITE);
    box(p,x-r+6,y,2*r-12,87,18,DEEP);
    box(p,x-r+9,y,2*r-18,80,16,i ? RGB(0xa28cf5) : RGB(0xff8963));
    int top=y<289 ? 289 : y;
    box(p,x-r+6,top,2*r-12,y+87-top,0,SEA);
    box(p,x-r,y,2*r,16,7,WHITE);
    for (int j=-r;j<r;j+=19) line(p,x+j,goal,x+j+8,goal,2,color);
    int count=aboard(v,i);
    int k=0,size=count ? clamp((r-3)/count,10,18) : 0;
    for (int j=0;j<v[BOXES];j++) if (v[ON+j]==i+1) {
        crate(p,x+(2*k+1-count)*size,y-size,size,v[MASS+j]);
        k++;
    }
    disk(p,post,goal,13,color);
    lab_star(p,post,goal,11);
    if (abs(y+8-goal)>5) arrow(p,x,y+29,0,goal>y+8 ? 7 : -7,WHITE);
}

static void harbor(const lab_t *s,canvas_t p)
{
    const int *v=s->world.v;
    box(p,0,289,480,191,0,AQUA);
    box(p,0,340,480,140,0,BLUE);
    box(p,14,102,452,82,26,WHITE);
    for (int j=0;j<v[BOXES];j++) {
        int x=(2*j+1)*240/v[BOXES];
        if (v[SELECTED]==j) disk(p,x,143,38,RGB(0xb6edf2));
        if (v[ON+j]) {
            disk(p,x,143,29,SKY);
            crate(p,x-10,143,14,v[MASS+j]);
            arrow(p,x+15,143,0,-7,SEA);
        } else crate(p,x,143,24,v[MASS+j]);
    }
    for (int i=0;i<5;i++) line(p,24+i*96,292,57+i*96,292,3,WHITE);
    for (int i=0;i<2 && v[BEAM+i];i++) boat_draw(&s->world,p,i);
    if (s->family.enabled) lab_item(p,2,315,(int)s->world.f[0]-15,42);
    if (v[PICKED]) crate(p,s->last_x,s->last_y,20,v[MASS+v[SELECTED]]);
}

// Open a gate for a measured pulse. Only a decrease in gravitational
// potential energy can drive passive flow. Buckets can lift water back uphill.
typedef struct { uint8_t volume[3],target[3],area[3]; } lock_t;
static const lock_t locks[]={
    {{6,0},    {3,3},   {1,1}},
    {{7,1},    {5,3},   {1,1}},
    {{8,1},    {6,3},   {2,1}},
    {{0,8,2},  {2,4,4}, {1,1,1}},
    {{8,0,1},  {4,3,2}, {1,1,1}},
    {{7,0,6},  {5,4,4}, {1,1,1}},
    {{8,0,1},  {3,4,2}, {1,2,1}},
    {{0,14,0}, {3,7,4}, {1,2,1}},
    {{0,0,8},  {3,2,3}, {2,1,1}}
};
enum { WATER=0, AREA=3, TARGET=6, TANKS=9, BUCKET=10, FLOW=11, SOURCE=12, END=13 };

static int surface(const int *v,int i,int volume) { return 318-volume*22/v[AREA+i]; }
static int tank_x(const int *v,int i) { return v[TANKS]==2 ? 126+228*i : 80+160*i; }
static int valve_x(const int *v,int i) { return v[TANKS]==2 ? 240 : 160+160*i; }

static void lock_init(lab_t *s)
{
    const lock_t *l=&locks[s->level-13];
    int *v=s->world.v;
    v[TANKS]=l->area[2] ? 3 : 2;
    for (int i=0;i<v[TANKS];i++) {
        int j=(s->variant&1u) ? v[TANKS]-1-i : i;
        v[AREA+i]=l->area[j];
        v[WATER+i]=l->volume[j];
        v[TARGET+i]=l->target[j];
        s->world.f[i]=surface(v,i,v[WATER+i]);
    }
}

static void transfer(int *v,int a,int b,int n)
{
    if (v[a]<n || v[b]+n>8*v[AREA+b]) return;
    v[a]-=n; v[b]+=n;
    v[FLOW]=36; v[SOURCE]=a; v[END]=b;
}

static void valve(lab_t *s,int i)
{
    int *v=s->world.v;
    int a=v[AREA+i],b=v[AREA+i+1];
    int pressure=v[i]*b-v[i+1]*a;
    if (2*abs(pressure)<=a+b) return;
    int from=i+(pressure<0);
    transfer(v,from,2*i+1-from,s->level==13 ? abs(pressure)/2 : 1);
}

static void lock_touch(lab_t *s,int x,int y,world_event_t e)
{
    int *v=s->world.v;
    if (e==WORLD_MOVE) return;
    int tank=clamp(x*v[TANKS]/480,0,v[TANKS]-1);
    if (e==WORLD_DOWN) {
        v[BUCKET]=0;
        for (int i=0;i<v[TANKS]-1;i++)
            if (abs(x-valve_x(v,i))<46 && abs(y-300)<50) {
                valve(s,i);
                return;
            }
        if (v[tank]>0) v[BUCKET]=tank+1;
    } else if (v[BUCKET]) {
        if (tank!=v[BUCKET]-1) transfer(v,v[BUCKET]-1,tank,1);
        v[BUCKET]=0;
    }
}

static bool lock_step(lab_t *s,int action)
{
    world_t *w=&s->world;
    int *v=w->v;
    if (action==1 || action==-1) valve(s,action==1 && v[TANKS]==3);
    if (v[FLOW]) --v[FLOW];
    bool match=!v[FLOW];
    for (int i=0;i<v[TANKS];i++) {
        w->f[i]+=.12f*(surface(v,i,v[i])-w->f[i]);
        if (v[i]!=v[TARGET+i]) match=false;
    }
    return match;
}

static void lock_draw(const lab_t *s,canvas_t p)
{
    const int *v=s->world.v;
    int n=v[TANKS];
    line(p,tank_x(v,0),300,tank_x(v,n-1),300,15,SEA);
    line(p,tank_x(v,0),300,tank_x(v,n-1),300,9,AQUA);
    bool varied=v[AREA]!=v[AREA+1] || (n>2 && v[AREA]!=v[AREA+2]);
    for (int i=0;i<n;i++) {
        int x=tank_x(v,i),y=(int)(s->world.f[i]+.5f);
        int r=(varied ? n==2 ? 41 : 32 : n==2 ? 73 : 51)*v[AREA+i];
        int goal=surface(v,i,v[TARGET+i]);
        int color=v[i]==v[TARGET+i] ? LEAF : PEACH;
        box(p,x-r-6,112,2*r+12,216,12,SEA);
        box(p,x-r,118,2*r,202,7,WHITE);
        box(p,x-r,y,2*r,320-y,0,AQUA);
        for (int j=1;j<=8;j++) line(p,x-r,318-22*j,x-r+7,318-22*j,1,SEA);
        for (int j=-r;j<r;j+=17) line(p,x+j,goal,x+j+8,goal,2,color);
        disk(p,x,goal,13,color);
        lab_star(p,x,goal,10);
    }
    for (int i=0;i<n-1;i++) {
        int x=valve_x(v,i),d=v[i]*v[AREA+i+1]-v[i+1]*v[AREA+i];
        disk(p,x,305,31,DEEP);
        disk(p,x,300,31,2*abs(d)>v[AREA+i]+v[AREA+i+1] ? MANGO : STONE);
        if (d) arrow(p,x,300,d>0 ? 11 : -11,0,WHITE);
        else line(p,x-10,300,x+10,300,3,WHITE);
    }
    if (v[FLOW]) {
        int a=tank_x(v,v[SOURCE]),b=tank_x(v,v[END]);
        lab_oval(p,b+(a-b)*v[FLOW]/36,341,11,7,BLUE);
    }
    if (v[BUCKET]) {
        int x=s->last_x,y=s->last_y;
        box(p,x-23,y-9,46,29,7,SEA);
        line(p,x-20,y-7,x+20,y-7,5,AQUA);
    }
}

// Follow the bright stars before mooring. Waypoints A..O form a 5x3 grid.
// Across a channel the current is smooth, with alternating directions on
// opposite shores in the last three puzzles.
typedef struct { char start,stop,stars[4],rocks[4]; } route_t;
static const route_t routes[]={
    {'F','J',"H",  ""},
    {'A','E',"M",  ""},
    {'K','O',"BI", ""},
    {'F','J',"C",  "H"},
    {'K','O',"AD", "GM"},
    {'A','E',"LN", "CH"},
    {'K','A',"CO", "GI"},
    {'F','E',"LCN","GI"},
    {'F','J',"DNB","GHI"},
    {'J','F',"H",  ""}
};

static const route_t *route(const lab_t *s)
{
    return &routes[s->level==22 && (s->variant&1) ? 9 : s->level-22];
}
enum { PILOT=0, TX=1, TY=2, FOUND=3, PX=0, PY=1, VX=2, VY=3 };
static int buoy_x(char id) { return 58+(id-'A')%5*91; }
static int buoy_y(const lab_t *s,char id)
{
    return 229+((id-'A')/5-1)*(s->variant&1 ? -84 : 84);
}

static int drift(const lab_t *s,int y)
{
    static const int speed[]={0,30,-38,0,40,-44,52,-62,74};
    int flow=speed[s->level-22];
    if (s->level>=28) flow=flow*clamp(229-y,-84,84)/84;
    return s->variant&2 ? -flow : flow;
}

// A rock is a hard boundary. Project out and remove just the inward velocity
// so that the duck can still glide around the edge instead of sticking.
static void reef(float *f,int x,int y)
{
    float dx=f[PX]-x,dy=f[PY]-y;
    float rr=dx*dx+dy*dy;
    if (rr>=48*48) return;
    float r=sqrtf(rr);
    if (r<.01f) { dx=1; dy=0; r=1; }
    dx/=r; dy/=r;
    f[PX]=x+48*dx; f[PY]=y+48*dy;
    float vn=f[VX]*dx+f[VY]*dy;
    if (vn<0) { f[VX]-=vn*dx; f[VY]-=vn*dy; }
}

static bool sail_step(lab_t *s)
{
    world_t *w=&s->world;
    int *v=w->v;
    float *f=w->f;
    const route_t *r=route(s);
    int x=clamp(w->roll+w->turn/2,-100,100),y=w->pitch;
    if (!s->held && (abs(x)>24 || abs(y)>24)) v[PILOT]=2;
    if (!v[PILOT]) return false;
    if (v[PILOT]==1) {
        x=clamp((v[TX]-(int)f[PX])*4,-156,156);
        y=clamp((v[TY]-(int)f[PY])*4,-156,156);
    } else {
        x=abs(x)<10 ? 0 : 2*x;
        y=abs(y)<10 ? 0 : 2*y;
    }
    f[VX]+=.07f*(x+drift(s,(int)f[PY])-f[VX]);
    f[VY]+=.07f*(y-f[VY]);
    f[PX]+=.01f*f[VX];
    f[PY]+=.01f*f[VY];
    if (f[PX]<42 || f[PX]>438) { f[PX]=f[PX]<42 ? 42 : 438; f[VX]=0; }
    if (f[PY]<128 || f[PY]>333) { f[PY]=f[PY]<128 ? 128 : 333; f[VY]=0; }
    for (const char *a=r->rocks;*a;a++) reef(f,buoy_x(*a),buoy_y(s,*a));
    char next=r->stars[v[FOUND]];
    float dx=f[PX]-buoy_x(next ? next : r->stop);
    float dy=f[PY]-buoy_y(s,next ? next : r->stop);
    if (dx*dx+dy*dy>29*29) return false;
    if (next) { ++v[FOUND]; return false; }
    return f[VX]*f[VX]+f[VY]*f[VY]<50*50;
}

static void sail_draw(const lab_t *s,canvas_t p)
{
    const world_t *w=&s->world;
    const route_t *r=route(s);
    int found=w->v[FOUND];
    box(p,0,95,480,385,0,AQUA);
    for (int y=122;y<=350;y+=41) {
        int speed=drift(s,y);
        int offset=(int)(w->ticks%9600u)*speed/100%96;
        for (int x=-96+offset;x<580;x+=96) {
            if (speed) arrow(p,x,y,speed>0 ? 7 : -7,0,RGB(0x9be8f2));
            else line(p,x-10,y,x+10,y,2,RGB(0x9be8f2));
        }
    }
    for (const char *a=r->rocks;*a;a++) {
        int x=buoy_x(*a),y=buoy_y(s,*a);
        lab_oval(p,x,y+6,34,22,SEA);
        lab_item(p,1,x,y,66);
        disk(p,x-11,y+10,10,LEAF);
        disk(p,x+4,y+8,7,MINT);
    }
    for (int i=found;r->stars[i];i++) {
        int x=buoy_x(r->stars[i]),y=buoy_y(s,r->stars[i]);
        if (i==found) disk(p,x,y,26+(w->ticks/30%2)*3,CREAM);
        disk(p,x,y,21,i==found ? MANGO : BLUE);
        lab_star(p,x,y,18);
    }
    int x=buoy_x(r->stop),y=buoy_y(s,r->stop);
    disk(p,x,y,34,WHITE);
    disk(p,x,y,30,r->stars[found] ? SEA : GREEN);
    disk(p,x,y,19,AQUA);
    for (int i=-1;i<=1;i+=2) for (int j=-1;j<=1;j+=2) disk(p,x+i*18,y+j*18,6,WHITE);
    x=(int)w->f[PX]; y=(int)w->f[PY];
    lab_oval(p,x,y+15,29,9,WHITE);
    lab_item(p,2,x,y,46);
}

void water_init(lab_t *s)
{
    if (s->level<4 || s->level>30) return;
    if (s->level<13) {
        boat_init(s);
        if (s->family.enabled) s->world.v[LOAD]=1+s->family.alternate;
    }
    else if (s->level<22) lock_init(s);
    else {
        char start=route(s)->start;
        s->world.f[PX]=buoy_x(start);
        s->world.f[PY]=buoy_y(s,start);
    }
}

void water_touch(lab_t *s,int x,int y,world_event_t event)
{
    if (s->level<4 || s->level>30 || s->solved) return;
    x=clamp(x,0,479); y=clamp(y,0,479);
    if (s->level<13) boat_touch(s,x,y,event);
    else if (s->level<22) lock_touch(s,x,y,event);
    else {
        int *v=s->world.v;
        v[TX]=x; v[TY]=y; v[PILOT]=1;
    }
}

void water_step(lab_t *s)
{
    if (s->level<4 || s->level>30 || s->solved) return;
    world_t *w=&s->world;
    int action=gesture(s);
    if (action) w->v[LATCH]=1;
    else if (abs(w->roll)<26 && abs(w->pitch)<26 && !w->pulse) w->v[LATCH]=0;
    bool match=s->level<13 ? boat_step(w,action) : s->level<22 ? lock_step(s,action) : sail_step(s);
    if (!match || (s->held && s->level<22)) w->v[SETTLED]=0;
    else if (++w->v[SETTLED]>=15) s->solved=true;
    if (s->family.enabled && !s->held && !match &&
        fabsf(w->f[0]-deck(w->v,0,cargo(w->v,0)))<.01f && fabsf(w->f[2])<.01f)
        s->active=false;
}

void water_draw(const lab_t *s,canvas_t p)
{
    if (s->level<4 || s->level>30) return;
    box(p,0,0,480,480,0,SKY);
    if (s->level<13) harbor(s,p);
    else if (s->level<22) lock_draw(s,p);
    else sail_draw(s,p);
}
