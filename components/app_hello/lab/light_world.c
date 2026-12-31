// SPDX-License-Identifier: Apache-2.0
// Light worlds rotate between mixing, imaging and tracing. Level recipes
// describe the apparatus. Success always follows the light arriving at a target.
#include "world.h"
#include <stdlib.h>

enum { MIX, IMAGE, REFLECT };
enum { MASK, FOCUS, GOAL, HELD, TURNED, X, Y, GATE, DRAG, DX, DY };
enum {
    NIGHT=RGB(0x554c8d), FLOOR=RGB(0x383361), RAIL=RGB(0x8276b5),
    PLUM=RGB(0x443566), PAPER=RGB(0xfff4c3), IVORY=RGB(0xfff7ec),
    AMBER=RGB(0xff944c), GLOW=RGB(0xffdd84), ICE=RGB(0x95eef5)
};

static const uint16_t colors[]={
    RGB(0x2b2647),RGB(0xff685f),RGB(0x4fe698),RGB(0xffdf43),
    RGB(0x5098ff),RGB(0xf988dd),RGB(0x66e8ff),WHITE
};

static int clamp(int value,int low,int high)
{
    return value<low ? low : value>high ? high : value;
}

static int family(const lab_t *s) { return (s->level-4)/3%3; }
static int recipe(const lab_t *s) { return (s->level-4)/9*3+(s->level-4)%3; }
static int vertical(const lab_t *s) { return s->variant%2 ? -1 : 1; }

static void flower(canvas_t p,int x,int y,int r,int color,bool lit)
{
    if (lit) disk(p,x,y,r+6,MINT);
    for (int j=-1;j<=1;j+=2) {
        disk(p,x+j*r/2,y,r/2,color);
        disk(p,x,y+j*r/2,r/2,color);
    }
    disk(p,x,y,r*3/5,color);
    disk(p,x,y,r/3,PLUM);
    if (lit) lab_star(p,x,y,r/3);
    else disk(p,x,y,r/5,PAPER);
}

// In RGB mode each switch contributes one primary. Cyan, magenta and yellow
// filters each absorb one primary from white, independent of their order.
static const uint8_t order[][6]={
    {1},{3},{7},{6},{1},{2,4},{1,3,6},{3,5,1,4},{6,1,5,3,4}
};

static int hue(const lab_t *s,int index)
{
    unsigned mask=order[recipe(s)][index],rotation=s->variant%3;
    return ((mask<<rotation)|(mask>>(3-rotation)))&7;
}

static bool filters(const lab_t *s)
{
    return (s->level>=13 && s->level<=15) || s->level==23;
}

static int mixed(const lab_t *s) { return s->world.v[MASK]^(filters(s) ? 7 : 0); }

static void palette(const lab_t *s,canvas_t p)
{
    int count=0;
    while (hue(s,count)) count++;
    for (int i=0;i<count;i++) {
        int x=240+(2*i-count+1)*42,y=136;
        bool next=i==s->world.v[GOAL];
        if (next) disk(p,x,y,36,GLOW);
        disk(p,x,y,31,PLUM);
        flower(p,x,y,24,colors[hue(s,i)],i<s->world.v[GOAL]);
        if (next) {
            line(p,x-7,y+39,x,y+32,3,GLOW);
            line(p,x+7,y+39,x,y+32,3,GLOW);
        }
    }
}

static void lights(const lab_t *s,canvas_t p)
{
    int mask=s->world.v[MASK];
    bool subtract=filters(s);
    palette(s,p);
    if (subtract) lab_torch(p,43,223,50);
    int beam=7;
    for (int i=0;i<3;i++) {
        int x=88+i*152,channel=1<<i;
        bool on=mask&channel;
        int color=colors[channel^(subtract ? 7 : 0)];
        if (subtract) {
            int u=119+86*i;
            line(p,u-(i ? 86 : 48),223,u,223,6,colors[beam]);
            if (on) beam&=~channel;
            line(p,x,278,u,252,3,on ? color : RAIL);
        } else {
            line(p,x,299,240,223,9,on ? color : RAIL);
            if (on) line(p,x,299,240,223,2,WHITE);
        }
        disk(p,x,314,39,PLUM);
        disk(p,x,310,37,s->world.v[FOCUS]==i ? GLOW : RAIL);
        disk(p,x,310,31,on ? WHITE : PLUM);
        disk(p,x,310,on ? 27 : 23,color);
        if (on) lab_star(p,x,310,15);
        else line(p,x-7,297,x+3,297,3,WHITE);
    }
    if (subtract) {
        line(p,291,223,401,223,6,colors[beam]);
        for (int i=0;i<3;i++) {
            int x=119+86*i;
            bool on=mask&(1<<i);
            box(p,x-12,192,24,62,9,on ? colors[7^(1<<i)] : RAIL);
            if (on) line(p,x-4,203,x-4,213,3,WHITE);
            else line(p,x-12,223,x+12,223,6,colors[7&~(mask&((1<<i)-1))]);
        }
    }
    int x=subtract ? 401 : 240;
    disk(p,x,223,42,PLUM);
    flower(p,x,223,34,colors[mixed(s)],s->solved);
}

// A movable point light, a pinhole camera and a small eclipse theatre use
// the same similar-triangle relation. The aperture reverses the image.
typedef struct { int x,y,g,center,size; } projection_t;

static projection_t project(int level,int x,int y,int gate)
{
    bool hole=level>=16 && level<=18;
    int gap=hole ? 240-x : x-80;
    int height=level>=25 ? 48 : 64;
    int d=hole ? 160 : 300;
    int size=height*d/gap;
    int center=hole ? gate+(gate-y)*d/gap : gate+(y-gate)*d/gap;
    return (projection_t){x,y,gate,center,size};
}

static projection_t image(const lab_t *s)
{
    const int *v=s->world.v;
    return project(s->level,v[X],v[Y],v[GATE]);
}

static projection_t guide(const lab_t *s)
{
    int d=vertical(s),l=s->level;
    switch (l) {
    case 7: return project(l,200,230,230-30*d);
    case 8: return project(l,270,230,230+22*d);
    case 9: return project(l,231,230,230+32*d);
    case 16: return project(l,124,230+35*d,230);
    case 17: return project(l,90,230-26*d,230);
    default: return project(l,154,230,230+19*d);
    }
}

static int planet_y(const lab_t *s,int i)
{
    int shift=((int)s->variant/2-1)*6;
    return 230+shift+(s->level==27 ? (2*i-3)*28 : (i-1)*66);
}

static bool dark(const lab_t *s,int i)
{
    if (s->level==27) return i==1 || i==2;
    return i==(s->variant%2 ? 2 : 0) || (s->level==26 && i==1);
}

static bool eclipse(const lab_t *s,canvas_t p,projection_t a)
{
    bool all=true;
    for (int i=0;i<(s->level==27 ? 4 : 3);i++) {
        int y=planet_y(s,i);
        int gap=abs(y-a.center)-a.size/2;
        bool target=dark(s,i);
        bool ok=target ? gap<=-14 : gap>=14;
        all&=ok;
        if (!p) continue;
        disk(p,380,y,18,ok ? MINT : AMBER);
        for (int dy=-14;dy<=14;dy++) {
            int edge=a.center-y-dy;
            for (int dx=-14;dx<=14;dx++) {
                if (dx*dx+dy*dy>196) continue;
                p[(y+dy)*480+380+dx]=edge*edge+dx*dx<=a.size*a.size/4 ? PLUM : SUN;
            }
        }
        disk(p,437,y,21,PLUM);
        disk(p,437,y,14,target ? WHITE : SUN);
        if (target) disk(p,443,y-4,12,PLUM);
        else lab_star(p,437,y,10);
    }
    return all;
}

static void adjust(lab_t *s,int x,int y,int gate)
{
    int l=s->level,*v=s->world.v;
    if (l>=25) {
        v[X]=clamp(x,190,288);
        int span=(v[X]-80)*123/300-24;
        v[Y]=clamp(y,230-span,230+span);
        s->solved=eclipse(s,NULL,image(s));
        return;
    }
    if (l<=9) {
        if (l!=7) v[X]=clamp(x,190,282);
        if (l!=8) v[GATE]=clamp(gate,195,265);
    } else {
        if (l!=16) v[X]=clamp(x,70,160);
        if (l==18) v[GATE]=clamp(gate,210,250);
        else {
            int span=123*(240-v[X])/160-32;
            v[Y]=clamp(y,230-span,230+span);
        }
    }
    projection_t a=image(s),b=guide(s);
    s->solved=abs(a.size-b.size)<=12 && abs(a.center-b.center)<=11;
}

static void arrows(canvas_t p,int x,int y,bool upright)
{
    int dx=upright ? 0 : 29,dy=upright ? 27 : 0;
    line(p,x-dx,y-dy,x+dx,y+dy,3,AMBER);
    for (int d=-1;d<=1;d+=2) for (int j=-1;j<=1;j+=2) {
        line(p,x+d*dx,y+d*dy,x+d*dx*2/3+j*dy/3,y+d*dy*2/3+j*dx/3,3,AMBER);
    }
}

static void kite(canvas_t p,int x,int y,int h,int color)
{
    int r=abs(h)/2;
    for (int i=0;i<r*2;i++) {
        int w=i<r ? i/2 : (2*r-i)/2;
        box(p,x-w,y-r+i,2*w+1,1,0,color);
    }
    disk(p,x,y-h/6,r/7,WHITE);
    line(p,x,y+h/4,x,y+h/3,2,PLUM);
}

static void camera(canvas_t p,const lab_t *s,projection_t a)
{
    box(p,224,100,32,257,15,PLUM);
    for (int d=-1;d<=1;d+=2) {
        line(p,a.x,a.y+d*32,240,a.g,2,GLOW);
        line(p,240,a.g,400,a.center-d*a.size/2,2,GLOW);
    }
    disk(p,240,a.g,9,WHITE);
    kite(p,a.x,a.y,64,CORAL);
    kite(p,400,a.center,-a.size,RGB(0xab67bc));
    if (s->level==18) arrows(p,279,a.g,true);
    else arrows(p,a.x-45,a.y,true);
    if (s->level>16) arrows(p,118,345,false);
}

static void cast(canvas_t p,const lab_t *s,projection_t a)
{
    bool moon=s->level>=25;
    for (int d=-1;d<=1;d+=2) line(p,80,a.g,380,a.center+d*a.size/2,3,GLOW);
    if (moon) {
        disk(p,74,a.g,36,SUN);
        lab_star(p,74,a.g,25);
        disk(p,a.x,a.y,24,ICE);
        disk(p,a.x-6,a.y-8,6,RAIL);
        disk(p,a.x+8,a.y+6,8,RAIL);
        disk(p,380,a.center,a.size/2,PLUM);
        eclipse(s,p,a);
        arrows(p,a.x-39,a.y,true);
    } else {
        lab_torch(p,46,a.g,59);
        lab_bunny(p,a.x,a.y,64,IVORY);
        lab_bunny(p,380,a.center,a.size,PLUM);
        if (s->level!=8) arrows(p,48,a.g-64,true);
    }
    if (s->level!=7) arrows(p,230,339,false);
}

static void theatre(const lab_t *s,canvas_t p)
{
    bool hole=s->level>=16 && s->level<=18;
    box(p,310,96,159,266,47,PAPER);
    if (hole) camera(p,s,image(s));
    else cast(p,s,image(s));
    if (s->level>=25) return;
    int color=s->solved ? MINT : AMBER;
    projection_t b=guide(s);
    for (int d=-1;d<=1;d+=2) {
        int x=hole ? 400 : 380;
        int y=b.center+d*b.size/2;
        line(p,x-42,y,x+42,y,3,color);
        for (int j=-1;j<=1;j+=2) line(p,x+j*42,y,x+j*42,y-12*d,3,color);
    }
}

// Four cardinal rays on a 5x3 grid. Slash swaps directions E↔N and W↔S;
// backslash swaps E↔S and W↔N. Each beam has to find its own flower.
typedef struct {
    uint8_t row,finish,other,bead,count,initial;
    uint8_t mirror[8];
} path_t;
enum { NONE=15 };
static const path_t routes[]={
    {1,2,NONE,NONE,1,1,{7}},
    {1,14,NONE,NONE,2,0,{6,11}},
    {0,3,NONE,NONE,3,4,{1,11,13}},
    {1,9,NONE,2,4,3,{5,0,3,8}},
    {0,2,NONE,12,4,4,{0,10,14,4}},
    {2,12,NONE,2,4,11,{11,1,3,13}},
    {0,9,2,NONE,3,4,{0,5,12}},
    {0,9,2,NONE,4,4,{1,6,13,3}},
    {0,4,14,NONE,8,60,{0,5,8,3,11,1,2,12}}
};

static int col(int cell) { return 128+cell%5*76; }
static int row(const lab_t *s,int y) { return 230+vertical(s)*(y-1)*80; }

static bool trace(canvas_t p,const lab_t *s,const path_t *path,int start,int end,int color)
{
    int x=-1,y=start,dx=1,dy=0;
    bool full=path->bead==NONE;
    for (int n=0;n<32;n++) {
        int prev=x;
        x+=dx;
        y+=dy;
        if (p) line(p,prev<0 ? 52 : 128+prev*76,row(s,y-dy),
                    clamp(128+x*76,0,479),clamp(row(s,y),102,355),4,color);
        if (x<0 || y<0 || x>=5 || y>=3) break;
        int cell=y*5+x;
        if (cell==end) return full;
        if (cell==path->finish || cell==path->other) break;
        full|=cell==path->bead;
        for (int i=0;i<path->count;i++) if (path->mirror[i]==cell) {
            int sign=s->world.v[MASK]&(1<<i) ? 1 : -1;
            int old=dx;
            dx=dy*sign;
            dy=old*sign;
            break;
        }
    }
    return false;
}

static bool mirrors(const lab_t *s,canvas_t p)
{
    const path_t *path=&routes[recipe(s)];
    bool dual=path->other!=NONE;
    int a=dual ? CORAL : SUN;
    bool first=trace(p,s,path,path->row,path->finish,a);
    bool second=!dual || trace(p,s,path,2,path->other,ICE);
    if (!p) return first && second;
    for (int i=0;i<=dual;i++) {
        int target=i ? path->other : path->finish;
        int yy=row(s,i ? 2 : path->row);
        lab_torch(p,40,yy,52);
        disk(p,73,yy,9,i ? ICE : a);
        flower(p,col(target),row(s,target/5),28,i ? ICE : a,i ? second : first);
    }
    if (path->bead!=NONE) {
        int x=col(path->bead),y=row(s,path->bead/5);
        disk(p,x,y,19,AMBER);
        lab_star(p,x,y,16);
    }
    for (int i=0;i<path->count;i++) {
        int cell=path->mirror[i],x=col(cell),y=row(s,cell/5);
        int h=vertical(s)*(s->world.v[MASK]&(1<<i) ? 22 : -22);
        disk(p,x,y,35,i==s->world.v[FOCUS] ? AMBER : RAIL);
        disk(p,x,y,31,PLUM);
        line(p,x-22,y-h,x+22,y+h,7,ICE);
        line(p,x-16,y-h*3/4,x+14,y+h*2/3,3,WHITE);
    }
    return first && second;
}

static void toggle(lab_t *s,int choice)
{
    int *v=s->world.v;
    v[FOCUS]=choice;
    v[MASK]^=1<<choice;
    if (family(s)==REFLECT) s->solved=mirrors(s,NULL);
    else if (mixed(s)==hue(s,v[GOAL])) {
        v[GOAL]++;
        s->solved=!hue(s,v[GOAL]);
    }
}

void light_init(lab_t *s)
{
    int *v=s->world.v;
    if (family(s)==REFLECT) {
        const path_t *path=&routes[recipe(s)];
        v[MASK]=path->initial;
        // Keep the first mirror turned away in every starting layout.
        int group=(int)s->variant/2;
        for (int i=1;i<path->count;i++) if (group && i%3==group) v[MASK]^=1<<i;
    } else if (family(s)==IMAGE) {
        int d=vertical(s);
        v[X]=s->level==7 ? 200 : s->level<=9 ? 193 : s->level==16 ? 124 :
             s->level==17 ? 143 : s->level==18 ? 94 : 264;
        v[Y]=230+(s->level==16 ? -22*d : s->level==17 ? 26*d : s->level>=25 ? 32*d : 0);
        v[GATE]=230+(s->level==7 ? 23*d : s->level==8 ? 22*d :
                   s->level==9 ? -25*d : s->level==18 ? -17*d : 0);
    }
}

static void drag(lab_t *s,int x,int y,world_event_t event)
{
    int *v=s->world.v;
    if (event==WORLD_DOWN) {
        v[DRAG]=s->level==7 || (s->level==9 && x<120) || (s->level==18 && x>=205);
    }
    if (v[DRAG]) adjust(s,v[X],v[Y],y);
    else adjust(s,x,y,v[GATE]);
}

void light_touch(lab_t *s,int x,int y,world_event_t event)
{
    if (s->solved) return;
    if (family(s)==IMAGE) { drag(s,x,y,event); return; }
    if (event!=WORLD_DOWN) return;
    if (family(s)==MIX) {
        for (int i=0;i<3;i++) if (abs(x-88-152*i)<=52 && abs(y-310)<=50) toggle(s,i);
    } else {
        const path_t *path=&routes[recipe(s)];
        for (int i=0;i<path->count;i++) {
            int cell=path->mirror[i];
            if (abs(x-col(cell))<=37 && abs(y-row(s,cell/5))<=39) toggle(s,i);
        }
    }
}

static int slide(int *rem,int speed)
{
    *rem+=abs(speed)>12 ? speed : 0;
    int step=*rem/110;
    *rem%=110;
    return step;
}

void light_step(lab_t *s)
{
    if (s->held || s->solved) return;
    int *v=s->world.v;
    int roll=s->world.roll,pitch=s->world.pitch;
    if (family(s)==IMAGE) {
        int dx=slide(v+DX,roll),dy=slide(v+DY,pitch);
        if (dx || dy) adjust(s,v[X]+dx,v[Y]+dy,v[GATE]+dy);
        return;
    }
    // A short lean selects the next lamp or mirror, a twist flips it once.
    int count=family(s)==MIX ? 3 : routes[recipe(s)].count;
    if (abs(roll)<24) v[HELD]=0;
    if (!v[HELD] && abs(roll)>50) {
        v[HELD]=1;
        v[FOCUS]=(v[FOCUS]+count+(roll>0 ? 1 : -1))%count;
    }
    if (abs(s->world.turn)<20) v[TURNED]=0;
    if ((!v[TURNED] && abs(s->world.turn)>48) || s->world.pulse) {
        v[TURNED]=1;
        toggle(s,v[FOCUS]);
    }
}

void light_draw(const lab_t *s,canvas_t p)
{
    box(p,0,0,480,480,0,NIGHT);
    box(p,0,362,480,118,0,FLOOR);
    lab_star(p,111,88,8);
    lab_star(p,357,78,10);
    switch (family(s)) {
    case MIX: lights(s,p); break;
    case IMAGE: theatre(s,p); break;
    case REFLECT: mirrors(s,p); break;
    }
}
