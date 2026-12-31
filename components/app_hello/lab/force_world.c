// SPDX-License-Identifier: Apache-2.0
#include "world.h"
#include <math.h>
#include <stdlib.h>

// Three tabletop experiments. Slots A..C hold positions or tooth phases,
// SLOT holds the fulcrum or the fixed pier. All coordinates are in pixels.
enum { GEARS=13, TOWER=22, A=0, B, C, SLOT, PICK, CONTACT, OPEN, TURNED, LATCH, STILL };
enum { LINK=3, COUNTERCLOCKWISE=5, CLOCKWISE=6 };
enum { SEA=RGB(0x097d83), JADE=RGB(0x10b69e), ORANGE=RGB(0xff9638),
       PLUM=RGB(0x554c8d), SKY=RGB(0xd2efff), LILAC=RGB(0xc2b9f0),
       BERRY=RGB(0xe7555a), PINK=RGB(0xff776c), GRAPE=RGB(0x6759ac) };

// Mass markers are dots. An orange handle identifies every movable part.
// Fulcrums and blocks can share a slot; two blocks cannot.
typedef struct { uint8_t position[4],mass[3],free; } lever_t;
static const lever_t levers[]={
    {{0,6,0,1},{1,1,0},8}, {{0,6,0,3},{1,2,0},8}, {{1,3,6,2},{1,1,2},8},
    {{1,6,0,3},{1,2,0},2}, {{0,1,3,3},{2,1,1},1}, {{1,4,0,3},{1,2,1},3},
    {{0,1,6,5},{1,1,1},11},{{1,4,6,2},{1,2,3},11},{{2,1,0,3},{1,2,3},7}
};

// Equal pitch means a turn through one tooth transfers precisely one tooth
// to a meshed neighbour. Larger wheels therefore rotate through less angle.
typedef struct { uint8_t teeth[3],phase[3],goals,couplings; } train_t;
static const train_t trains[]={
    {{8,8,0},{1,0,0},1,0}, {{6,12,0},{0,3,0},2,0}, {{6,8,10},{3,5,7},5,0},
    {{8,8,0},{1,2,0},3,1}, {{8,8,8},{6,3,5},7,1},  {{6,6,10},{4,2,7},7,2},
    {{8,8,8},{1,3,1},7,3}, {{6,8,10},{5,2,3},7,3}, {{12,6,10},{4,5,2},7,3}
};

// Plan from bottom to top, with the fixed pier last. The last three
// towers must also support a one-unit cargo at a fixed overhead position.
typedef struct { uint8_t at[4],mass[3],half[4],free,cargo; } tower_t;
static const tower_t towers[]={
    {{4,4,1,4},{1,1,1},{66,66,42,48},4,0},
    {{3,1,4,3},{1,1,1},{66,66,42,48},2,0},
    {{2,5,4,5},{1,1,2},{66,66,42,48},1,0},
    {{1,2,5,4},{1,1,1},{66,66,42,48},3,0},
    {{2,4,7,4},{1,1,3},{66,66,42,33},5,0},
    {{4,6,7,4},{2,1,2},{66,66,42,24},6,0},
    {{1,7,6,4},{3,1,1},{95,96,65,25},7,2},
    {{7,1,2,4},{2,2,2},{100,108,68,19},7,6},
    {{1,6,6,4},{3,2,1},{100,108,68,19},7,2}
};

static int clamp(int n,int lo,int hi) { return n<lo ? lo : n>hi ? hi : n; }
static int slot(int i) { return 60+60*i; }
static int centre(int i) { return 72+42*i; }
static int row(int j) { return 288-56*j; }
static int flip(const lab_t *s,int i,int last) { return s->variant%2 ? last-i : i; }
static const lever_t *lever(const lab_t *s) { return &levers[s->level-4]; }
static const train_t *train(const lab_t *s) { return &trains[s->level-GEARS]; }
static const tower_t *tower(const lab_t *s) { return &towers[s->level-TOWER]; }

static int torque(const lab_t *s)
{
    const int *v=s->world.v;
    int sum=0;
    for (int i=0;i<3;i++) sum+=(v[i]-v[SLOT])*lever(s)->mass[i];
    return sum;
}

// Test the centre of mass above *each* joint, rather than the overall
// centre only. Reserve a three-pixel margin at the edge of the overlap.
static int stability(const lab_t *s,int *marks)
{
    const int *v=s->world.v;
    const tower_t *t=tower(s);
    int mass=t->cargo!=0;
    int sum=mass*centre(flip(s,t->cargo,8));
    int stable=0;
    if (!mass || abs(sum-centre(v[C]))<t->half[C]-3) stable|=8;
    for (int j=C;j>=A;j--) {
        mass+=t->mass[j];
        sum+=centre(v[j])*t->mass[j];
        int k=j ? j-1 : SLOT;
        if (marks) marks[j]=(sum+mass/2)/mass;
        if (abs(sum-mass*centre(v[j]))<mass*(t->half[j]-3) &&
            abs(sum-mass*centre(v[k]))<mass*(t->half[k]-3)) stable|=1<<j;
    }
    return stable;
}

static int wheel_x(const train_t *t,int open,int i)
{
    if (i==A) return 240-5*(t->teeth[B]+(t->teeth[C] ? t->teeth[A] : 0))-(open&1 ? 36 : 0);
    if (i==C) return 240+5*(t->teeth[B]+t->teeth[C])+(open&2 ? 36 : 0);
    return t->teeth[C] ? 240 : 240+t->teeth[A]*5;
}

static int coupling_x(const train_t *t,int j) { return !t->teeth[C] ? 240 : j ? 330 : 150; }

static void rotate_train(lab_t *s,int selected,int teeth)
{
    const train_t *t=train(s);
    int *v=s->world.v;
    int lo=v[OPEN]&1 ? 1 : 0,hi=v[OPEN]&2 ? 1 : 2;
    if (selected<lo || selected>hi) lo=hi=selected;
    for (int i=lo;i<=hi;i++) {
        int n=t->teeth[i];
        if (!n) continue;
        int d=(selected+i)%2 ? -teeth : teeth;
        v[i]=((v[i]+d)%n+n)%n;
        s->world.f[i]-=d; // Residual angle, in teeth, for animated meshing.
    }
}

static bool aligned(const lab_t *s)
{
    const int *v=s->world.v;
    if (v[OPEN]) return false;
    for (int j=0;j<3;j++) if ((train(s)->goals&(1<<j)) && v[j]) return false;
    return true;
}

void force_init(lab_t *s)
{
    int *v=s->world.v;
    // Three starting arrangements, each playable from both directions.
    int options=1,alt=(s->variant/2)%3;
    if (s->level<GEARS) {
        const lever_t *t=lever(s);
        for (int j=0;j<4;j++) v[j]=flip(s,t->position[j],6);
        if (alt) {
            static const uint8_t offsets[][3]={
                {SLOT,2,3},{SLOT,2,1},{SLOT,1,3},{B,5,3},{A,2,5},
                {A,3,6},{SLOT,4,1},{SLOT,1,3},{A,3,4}
            };
            const uint8_t *layout=offsets[s->level-4];
            v[layout[0]]=flip(s,layout[alt],6);
            if (s->level==4) v[B]=flip(s,alt==1 ? 6 : 4,6);
        }
        options=t->free;
        s->world.f[0]=clamp(torque(s)*3,-12,12);
    } else if (s->level<TOWER) {
        const train_t *t=train(s);
        for (int j=0;j<3;j++)
            v[j]=t->phase[j] ? flip(s,t->phase[j],t->teeth[j]) : 0;
        if (alt) {
            rotate_train(s,A,s->variant%2 ? -alt : alt);
            for (int j=0;j<3;j++) s->world.f[j]=0;
        }
    } else {
        const tower_t *t=tower(s);
        for (int j=0;j<4;j++) v[j]=flip(s,t->at[j],8);
        if (alt) {
            static const uint8_t offsets[][3]={
                {C,0,2},{B,0,2},{A,0,1},{A,0,2},{A,1,3},
                {B,5,3},{A,2,3},{A,6,5},{A,2,3}
            };
            const uint8_t *layout=offsets[s->level-TOWER];
            v[layout[0]]=flip(s,layout[alt],8);
        }
        options=t->free;
    }
    for (int j=0;j<4;j++) if (options&(1<<j)) { v[PICK]=j; break; }
    v[CONTACT]=-1;
}

static void shift(lab_t *s,int j,int index)
{
    int *v=s->world.v;
    if (s->level>=TOWER) {
        int margin=tower(s)->half[j]>68;
        v[j]=clamp(index,margin,8-margin);
    } else if (j==SLOT) v[j]=clamp(index,1,5);
    else {
        int target=clamp(index,0,6);
        for (int i=0;i<3;i++) if (i!=j && lever(s)->mass[i] && v[i]==target) return;
        v[j]=target;
    }
}

static int hit(const lab_t *s,int x,int y)
{
    const int *v=s->world.v;
    if (s->level<GEARS) {
        const lever_t *t=lever(s);
        if (y>=266) return (t->free&8) ? SLOT : -1;
        for (int j=0;j<3;j++)
            if ((t->free&(1<<j)) && abs(x-slot(v[j]))<=30) return j;
        // Empty slots accept a tap to move the selected weight.
        return v[PICK]!=SLOT ? v[PICK] : -1;
    }
    if (s->level<TOWER) {
        const train_t *t=train(s);
        if (abs(y-320)<=36) {
            if (!t->couplings && abs(x-190)<=40) return COUNTERCLOCKWISE;
            if (!t->couplings && abs(x-290)<=40) return CLOCKWISE;
            for (int i=0;i<2;i++)
                if ((t->couplings&(1<<i)) && abs(x-coupling_x(t,i))<=60) return LINK+i;
        }
        for (int i=0;i<3;i++)
            if (t->teeth[i] && abs(x-wheel_x(t,v[OPEN],i))<=5*t->teeth[i] &&
                abs(y-210)<=5*t->teeth[i]+12) return i;
    } else {
        for (int i=0;i<3;i++) if ((tower(s)->free&(1<<i)) && abs(y-row(i))<=28) return i;
    }
    return -1;
}

void force_touch(lab_t *s,int x,int y,world_event_t event)
{
    int *v=s->world.v;
    if (event==WORLD_DOWN) {
        v[CONTACT]=hit(s,x,y);
        v[TURNED]=0;
        if (v[CONTACT]>=0 && (v[CONTACT]<3 || s->level<GEARS)) v[PICK]=v[CONTACT];
        return;
    }
    int j=v[CONTACT];
    if (j<0) return;
    if (s->level<GEARS) shift(s,j,(x-30)/60);
    else if (s->level>=TOWER) shift(s,j,(x-51)/42);
    else if (j>=LINK) {
        if (event==WORLD_UP && hit(s,x,y)==j) {
            if (j>=COUNTERCLOCKWISE) rotate_train(s,v[PICK],j==CLOCKWISE ? 1 : -1);
            else v[OPEN]^=1<<(j-LINK);
        }
    } else {
        int steps=(x-s->origin_x)/28;
        if (event==WORLD_UP && !steps && !v[TURNED] && abs(y-s->origin_y)<24) steps=1;
        rotate_train(s,j,steps-v[TURNED]);
        v[TURNED]=steps;
    }
    if (event==WORLD_UP) v[CONTACT]=-1;
}

static void tilt(lab_t *s)
{
    world_t *w=&s->world;
    int *v=w->v;
    bool gear=s->level>=GEARS && s->level<TOWER;
    int n=w->roll;
    if (gear) {
        if (abs(w->compass)>abs(n)) n=w->compass;
        if (abs(w->turn)>abs(n)) n=w->turn;
    }
    if (abs(n)<25) v[LATCH]=0;
    if (s->held || abs(n)<53 || v[LATCH]) return;
    v[LATCH]=1;
    int d=n>0 ? 1 : -1,j=v[PICK];
    if (gear) rotate_train(s,j,d);
    else shift(s,j,v[j]+d);
}

void force_step(lab_t *s)
{
    world_t *w=&s->world;
    tilt(s);
    bool ok;
    if (s->level<GEARS) {
        int moment=torque(s);
        w->f[0]+=(clamp(moment*3,-12,12)-w->f[0])*.13f;
        ok=moment==0;
    } else if (s->level<TOWER) {
        for (int j=0;j<3;j++) w->f[j]=fabsf(w->f[j])>.01f ? w->f[j]*.77f : 0;
        ok=aligned(s);
    } else ok=stability(s,NULL)==15;
    w->v[STILL]=!s->held && ok ? w->v[STILL]+1 : 0;
    s->solved=w->v[STILL]>=32;
}

static void grip(canvas_t p,int x,int y,int gap,int color)
{
    for (int d=-1;d<=1;d+=2) {
        line(p,x+d*gap,y,x+d*(gap-6),y-6,2,color);
        line(p,x+d*gap,y,x+d*(gap-6),y+6,2,color);
    }
}

static void brick(canvas_t p,int x,int y,int half,int mass,bool movable,bool selected)
{
    if (selected) box(p,x-half-3,y-29,2*half+6,58,15,WHITE);
    box(p,x-half,y-26,2*half,52,12,movable ? BERRY : PLUM);
    box(p,x-half,y-26,2*half,45,12,movable ? PINK : GRAPE);
    line(p,x-half+10,y-19,x-half+18,y-19,2,movable ? CREAM : LILAC);
    for (int i=1-mass;i<mass;i+=2) disk(p,x+i*7,y-3,5,CREAM);
    if (movable) grip(p,x,y+(half<42 ? 13 : -3),half-9,CREAM);
}

static int beam_y(const lab_t *s,int x)
{
    return 246+(int)((x-slot(s->world.v[SLOT]))*s->world.f[0]/100);
}

static void draw_lever(const lab_t *s,canvas_t p)
{
    const lever_t *t=lever(s);
    const int *v=s->world.v;
    int x=slot(v[SLOT]);
    box(p,0,0,480,480,0,RGB(0xffefd2));
    lab_oval(p,114,454,256,134,RGB(0xc6efcb));
    lab_oval(p,404,458,246,154,RGB(0x9fdfbd));
    // A spirit level. The bubble rises towards the high side.
    box(p,170,102,140,34,17,WHITE);
    box(p,177,107,126,24,12,RGB(0x94ddd3));
    for (int d=-1;d<=1;d+=2) line(p,240+d*15,108,240+d*15,130,1,SEA);
    disk(p,240-(int)(4*s->world.f[0]),119,10,torque(s) ? WHITE : GREEN);
    if (t->free&8) {
        line(p,107,342,373,342,7,SEA);
        for (int j=1;j<=5;j++) disk(p,slot(j),342,3,WHITE);
    }
    for (int j=0;j<96;j++) {
        int w=3+j/2;
        box(p,x-w,246+j,2*w,1,0,t->free&8 ? ORANGE : GRAPE);
    }
    if (t->free&8) grip(p,x,315,22,WHITE);
    for (int i=40;i<449;i+=22) line(p,i,246,i+8,246,2,RGB(0xe3c3a2));
    line(p,46,beam_y(s,46),434,beam_y(s,434),14,SEA);
    line(p,46,beam_y(s,46)-4,434,beam_y(s,434)-4,10,JADE);
    for (int j=0;j<=6;j++) disk(p,slot(j),beam_y(s,slot(j))-2,4,WHITE);
    disk(p,x,246,14,WHITE);
    disk(p,x,246,8,SUN);
    for (int j=0;j<3;j++) if (t->mass[j]) {
        int u=slot(v[j]);
        brick(p,u,beam_y(s,u)-41,26,t->mass[j],t->free&(1<<j),v[PICK]==j);
    }
}

static void wheel(const lab_t *s,canvas_t p,int i)
{
    const train_t *t=train(s);
    const int *v=s->world.v;
    int n=t->teeth[i],r=n*5,x=wheel_x(t,v[OPEN],i),y=210;
    int face=i==1 ? JADE : PINK,edge=i==1 ? SEA : BERRY;
    float a=6.2831853f/n,remaining=s->world.f[i];
    // A half-pitch offset puts teeth in the gaps of the adjacent wheel.
    for (int k=0;k<n;k++) {
        float angle=(k+remaining+(i==1 ? .5f : 0))*a;
        int u=(int)(r*cosf(angle)),h=(int)(r*sinf(angle));
        line(p,x+u*2/3,y+h*2/3,x+u,y+h,7,edge);
        line(p,x+u*2/3,y+h*2/3-2,x+u,y+h-2,5,face);
    }
    disk(p,x,y,r-5,edge);
    disk(p,x,y-3,r-6,face);
    if (v[PICK]==i) disk(p,x,y,r-10,CREAM);
    disk(p,x,y,r-13,edge);
    float angle=(v[i]+remaining)*a;
    int u=x+(int)((r-14)*sinf(angle)),h=y-(int)((r-14)*cosf(angle));
    bool target=t->goals&(1<<i);
    int mark=!target ? face : v[i] || remaining ? SUN : GREEN;
    if (target) {
        disk(p,x,y-r-27,15,mark);
        lab_star(p,x,y-r-27,11);
    }
    line(p,x,y,u,h,4,CREAM);
    disk(p,x,y,8,CREAM);
    disk(p,x,y,4,PLUM);
    disk(p,u,h,10,mark);
    if (target) lab_star(p,u,h,9);
}

static void draw_gears(const lab_t *s,canvas_t p)
{
    const train_t *t=train(s);
    box(p,0,0,480,480,0,PLUM);
    for (int i=0;i<12;i++) {
        int x=20+440*(i%2),y=112+i*22;
        if (i%3) disk(p,x,y,3,LILAC);
        else lab_star(p,x,y,10);
    }
    for (int j=0;j<3;j++) if (t->teeth[j]) wheel(s,p,j);
    if (!t->couplings) {
        for (int d=-1;d<=1;d+=2) {
            disk(p,240+50*d,320,27,CREAM);
            disk(p,240+50*d,320,23,JADE);
        }
        grip(p,240,320,53,WHITE);
    }
    for (int j=0;j<2;j++) if (t->couplings&(1<<j)) {
        int x=coupling_x(t,j);
        bool split=s->world.v[OPEN]&(1<<j);
        box(p,x-57,293,114,54,25,CREAM);
        box(p,x-52,298,104,44,20,split ? ORANGE : JADE);
        int d=split ? 26 : 12;
        for (int k=-1;k<=1;k+=2) {
            disk(p,x+d*k,320,13,WHITE);
            disk(p,x+d*k,320,6,PLUM);
        }
        if (!split) line(p,x-11,320,x+11,320,4,PLUM);
    }
}

static void joint(canvas_t p,int x,int y,bool ok)
{
    disk(p,x,y,11,WHITE);
    disk(p,x,y,9,ok ? GREEN : BERRY);
    if (ok) line(p,x-4,y,x-1,y+3,1,WHITE);
    line(p,x-(ok ? 1 : 4),y+3,x+4,y-4,1,WHITE);
    if (!ok) line(p,x-4,y-4,x+4,y+3,1,WHITE);
}

static void draw_tower(const lab_t *s,canvas_t p)
{
    int marks[3],status=stability(s,marks);
    const tower_t *t=tower(s);
    const int *v=s->world.v;
    box(p,0,0,480,480,0,SKY);
    lab_oval(p,63,156,47,13,WHITE);
    disk(p,76,144,23,WHITE);
    lab_oval(p,425,229,48,16,WHITE);
    disk(p,407,221,25,WHITE);
    lab_oval(p,240,450,334,104,RGB(0x8cd6eb));
    int half=t->half[SLOT],x=centre(v[SLOT]);
    box(p,x-half,316,2*half,38,8,SEA);
    box(p,x-half-8,342,2*half+16,15,7,JADE);
    box(p,x-half,316,2*half,12,6,JADE);
    for (int j=0;j<3;j++) {
        for (int i=0;i<=8;i++) disk(p,centre(i),row(j),3,RGB(0x96c1d9));
        brick(p,centre(v[j]),row(j),t->half[j],t->mass[j],t->free&(1<<j),v[PICK]==j);
    }
    for (int j=0;j<3;j++) joint(p,marks[j],row(j)+28,status&(1<<j));
    if (t->cargo) {
        x=centre(flip(s,t->cargo,8));
        lab_ball(p,x,124,57);
        joint(p,x,149,status&8);
    }
}

void force_draw(const lab_t *s,canvas_t p)
{
    if (s->level<GEARS) draw_lever(s,p);
    else if (s->level<TOWER) draw_gears(s,p);
    else draw_tower(s,p);
    if (s->solved) {
        lab_star(p,94,114,19);
        lab_star(p,387,159,21);
    }
}
