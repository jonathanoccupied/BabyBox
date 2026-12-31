// SPDX-License-Identifier: Apache-2.0
#include "art.h"
#include "family.h"
#include "levels.h"
#include "world.h"
#include <math.h>
#include <stdlib.h>

static void controls(const lab_t *g,canvas_t p)
{
    disk(p,58,61,37,RGB(0xdecfb7));
    disk(p,58,56,37,WHITE);
    line(p,72,56,40,56,4,INK);
    line(p,40,56,54,42,4,INK);
    line(p,40,56,54,70,4,INK);
    disk(p,422,61,37,RGB(0x008b87));
    disk(p,422,56,37,g->sound_error ? STONE : RGB(0x10b69e));
    if (g->picker) {
        int dir=g->sheet ? -1 : 1;
        if (g->page==LAB_ENGINEER) disk(p,422,56,39,CREAM);
        else for (int i=-1;i<=1;i+=2) line(p,431-9+dir*8,56,422-dir*8,56+16*i,4,WHITE);
        return;
    }
    if (advanced(g) && !g->family.enabled) {
        disk(p,422,49,16,WHITE);
        box(p,414,56,16,14,4,WHITE);
        line(p,418,76,426,76,2,WHITE);
        line(p,422,47,422,60,2,MINT);
    } else {
    box(p,401,48,8,16,2,WHITE);
    for (int i=0;i<=12;i++) box(p,409+i,48-i,1,17+2*i,0,WHITE);
    for (int r=9;r<=17;r+=8)
        for (int i=-r;i<=r;i++) disk(p,425+r-i*i/(2*r),56+i,2,WHITE);

    }
    if (g->page==LAB_MENU) return;
    box(p,112,21,256,72,30,RGB(0xd8d2bf));
    box(p,112,17,256,72,30,WHITE);
    if (!g->family.enabled) for (int i=0;i<4;i++)
        box(p,134+i%2*17,39+i/2*17,13,13,4,i==0 ? CORAL : MINT);
    int x=g->family.enabled ? FAMILY_RETRY : LAB_RETRY_X;
    int y=g->family.enabled ? FAMILY_ROW : LAB_BUTTON_Y;
    disk(p,x,y+5,37,RGB(0xe8a12d));
    disk(p,x,y,37,RGB(0xffbf26));
    disk(p,x,y,21,WHITE);
    disk(p,x,y,14,RGB(0xffbf26));
    box(p,x+2,y-23,18,16,0,RGB(0xffbf26));
    line(p,x,y-18,x+9,y-18,3,WHITE);
    line(p,x,y-28,x+10,y-18,3,WHITE);
    line(p,x,y-8,x+10,y-18,3,WHITE);
    x=g->family.enabled ? FAMILY_PASS : LAB_NEXT_X;
    disk(p,x,y+5,37,RGB(0x008b87));
    disk(p,x,y,37,RGB(0x10b69e));
    if (g->family.enabled) { family_controls(g,p); return; }
    line(p,x-6,y-14,x+9,y,5,WHITE);
    line(p,x-6,y+14,x+9,y,5,WHITE);
    if (g->solved) {
        lab_star(p,x-43,y-20,12);
        lab_star(p,x+31,y-35,15);
    }
}

static void prize(canvas_t p,int x,int y,int size)
{
    // Five-point star. Draw spokes with rounded tips, then a lighter inset.
    static const int v[][2]={{0,-20},{19,-6},{12,16},{-12,16},{-19,-6}};
    for (int i=0;i<2;i++) {
        int color=i ? RGB(0xffdc4c) : RGB(0xf48348);
        int r=size-i*3;
        disk(p,x,y,r/2+2,color);
        for (int k=0;k<5;k++)
            for (int n=6;n<=18;n++)
                disk(p,x+v[k][0]*r*n/400,y+v[k][1]*r*n/400,(20-n)*r/34+1,color);
    }
}

static void arrow(canvas_t p,int x,int y,int d,int color)
{
    line(p,x-42*d,y,x+42*d,y,3,color);
    line(p,x+28*d,y-12,x+42*d,y,3,color);
    line(p,x+28*d,y+12,x+42*d,y,3,color);
}

static void discoveries(const lab_t *s,canvas_t p)
{
    // An engineering kit and a trail alternating topics, both directly playable.
    box(p,108,16,120,82,27,RGB(0xe7a353));
    box(p,108,12,120,82,27,RGB(0xffdb8b));
    box(p,252,16,120,82,27,RGB(0x5cc6c0));
    box(p,252,12,120,82,27,RGB(0xa8f2dd));
    line(p,168,25,168,34,3,INK); disk(p,168,23,5,CORAL);
    box(p,141,30,54,33,11,INK); box(p,146,34,44,24,8,WHITE);
    for (int k=-1;k<=1;k+=2) disk(p,168+10*k,46,5,INK);
    line(p,289,49,299,34,5,CORAL); line(p,299,34,311,45,5,CORAL);
    line(p,311,45,331,27,5,CORAL);
    disk(p,289,49,7,WHITE); disk(p,289,49,4,MINT); prize(p,332,28,15);
    for (int i=1;i<=5;i++) {
        if (!s->completed[i]) continue;
        int x=i==5 ? 115 : i%2 ? 40 : 267;
        int y=i==5 ? 90 : (i<=2 ? 269 : 450);
        int n=__builtin_popcount(s->completed[i]);
        int width=i==5 ? 104 : 172;
        line(p,x,y,x+width,y,5,WHITE);
        line(p,x,y,x+n*width/lab_limit(i),y,4,GREEN);
    }
}

static void picker(const lab_t *s,canvas_t p)
{
    box(p,0,0,480,480,0,CREAM);
    for (int i=0;i<15;i++) {
        int n=15*s->sheet+i+1;
        bool current=n==s->level;
        bool done=s->completed[s->page]&(1u<<(n-1));
        int x=239+i%3*90,y=140+i/3*72;
        if (current) box(p,x-43,y-36,86,70,27,CORAL);
        box(p,x-39,y-31,78,62,23,done ? SOFT : WHITE);
        if (done) prize(p,x+25,y-18,12);
        if (i%3==0) {
            int tones[]={MINT,RGB(0x499bd9),SUN,CORAL,RGB(0x9782e3)};
            disk(p,41,y,21,tones[i/3]);
            for (int j=0;j<=i/3;j++) disk(p,41+(2*j-i/3)*4,y,3,WHITE);
        }
    }
}

static void miniature_track(canvas_t p)
{
    static const int points[][2]={{44,165},{61,171},{72,183},{93,226},{104,239},
        {117,246},{135,248},{154,246},{169,240},{189,213},{199,207},{211,206}};
    for (int k=0;k<2;k++) {
        int d=k*5;
        for (unsigned i=1;i<sizeof(points)/sizeof(points[0]);i++)
            line(p,points[i-1][0],points[i-1][1]-d,points[i][0],points[i][1]-d,
                 k ? 4 : 10,k ? WHITE : RGB(0x2378a8));
    }
    lab_ball(p,102,187,73);
    lab_bell(p,195,161,68,0);
    lab_star(p,143,143,13);
}

static void menu(canvas_t p)
{
    static const lab_t miniature={.angle=-12,.arm={116,116},.blocks={2,1}};
    box(p,0,0,480,480,0,CREAM);

    box(p,20,113,213,168,36,RGB(0xabe3ff));
    miniature_track(p);
    int frame=RGB(0x166a8b);
    box(p,247,113,213,168,36,RGB(0xb1f3dd));
    box(p,268,159,171,99,25,frame);
    box(p,277,142,153,99,20,RGB(0xb1f3dd));
    box(p,267,142,174,23,0,RGB(0xb1f3dd));
    line(p,273,164,273,202,4,frame);
    line(p,434,164,434,202,4,frame);
    box(p,277,185,153,64,16,RGB(0x38b8df));
    lab_item(p,2,326,164,74);
    lab_item(p,1,392,228,62);
    disk(p,378,199,5,WHITE);
    disk(p,390,181,7,WHITE);
    box(p,20,294,213,168,36,RGB(0xffeb9c));
    lab_beam(p,&miniature,true);
    box(p,247,294,213,168,36,RGB(0x9f96e8));
    for (int i=0;i<113;i++) {
        int h=22+i*48/113;
        box(p,311+i,379-h,1,2*h,0,RGB(0xfff3b1));
    }
    lab_bunny(p,390,377,119,RGB(0x4f458c));
    lab_bunny(p,345,377,75,RGB(0xfff7ec));
    lab_torch(p,289,380,52);
    lab_star(p,293,332,12);
    lab_star(p,316,434,10);
}

static void cloud(canvas_t p,int x,int y)
{
    disk(p,x-23,y+4,17,WHITE);
    disk(p,x+5,y-4,25,WHITE);
    disk(p,x+30,y+3,13,WHITE);
    box(p,x-23,y,57,20,5,WHITE);
}

// Write along scanlines in 32 px strips. A column-at-a-time fill would
// touch a different external RAM cache line on every single pixel.
typedef struct { uint16_t y[32]; uint8_t extra[32]; } strip_t;

static void rail_column(canvas_t p,strip_t *strip,int x,int y,int slope)
{
    strip->y[x%32]=(uint16_t)y;
    strip->extra[x%32]=(uint8_t)slope;
    if (x%32!=31) return;
    int start=480;
    for (int j=0;j<32;j++) if (strip->y[j]<start) start=strip->y[j];
    for (int row=start;row<480;row++) {
        uint16_t *out=p+row*480+x-31;
        for (int j=0;j<32;j++) {
            int dy=row-strip->y[j],extra=strip->extra[j];
            if (dy<0) continue;
            if (dy<8+extra/4) out[j]=CREAM;
            else if (dy<38+extra) out[j]=RGB(0xf59e47);
            else if (dy<46+extra) out[j]=RGB(0xbd6e49);
            else out[j]=RGB(0xffe298);
        }
    }
}

static void track(canvas_t p)
{
    // The solver supplies the sphere center. Offset by its radius along the
    // local normal so it touches the lip even on the steepest part of the run.
    strip_t strip;
    int x=0,y=136,thickness=0;
    for (int i=68;i<=448;i+=4) {
        float slope=(lab_track_y(i+1)-lab_track_y(i-1))*.5f;
        float radius=39.0f/sqrtf(1+slope*slope);
        int xx=(int)(i-slope*radius),yy=(int)(lab_track_y(i)+radius);
        if (xx<=x) continue;
        int steep=(int)(14*fabsf(slope));
        for (int k=x;k<xx && k<480;k++) {
            int h=thickness+(steep-thickness)*(k-x)/(xx-x);
            rail_column(p,&strip,k,y+(yy-y)*(k-x)/(xx-x),h);
        }
        thickness=steep;
        x=xx;
        y=yy;
    }
    for (;x<480;x++) rail_column(p,&strip,x,y,0);
}

static void target(canvas_t p,int x,int y)
{
    static const int pair[][2]={{36,0},{35,7},{33,14},{30,20},{25,25},{20,30},{14,33},{7,35},{0,36}};
    disk(p,x,y,35,RGB(0xf4fcfd));
    for (int i=0;i<8;i+=2) {
        int a=pair[i][0],b=pair[i][1],c=pair[i+1][0],d=pair[i+1][1],color=RGB(0x176d89);
        line(p,x+a,y+b,x+c,y+d,2,color);
        line(p,x-b,y+a,x-d,y+c,2,color);
        line(p,x-a,y-b,x-c,y-d,2,color);
        line(p,x+b,y-a,x+d,y-c,2,color);
    }
}

static void hills(const lab_t *g,canvas_t p)
{
    // Offset the sampled center path by the ball radius. Taking the envelope
    // of nearby samples avoids a folded rail at the two tight valleys.
    static const int dy[]={32,32,32,31,31,30,30,29,28,26,25,23,21,19,15,11,0};
    for (int layer=0;layer<2;layer++) {
        int last=0;
        for (int x=32;x<=452;x+=4) {
            int y=0;
            for (int k=-32;k<=32;k+=4) {
                int edge=(int)lab_path_y(g,x+k)+dy[abs(k)/2];
                if (edge>y) y=edge;
            }
            if (last) line(p,x-4,last,x,y,layer ? 6 : 10,layer ? WHITE : RGB(0x176d89));
            last=y;
        }
    }
    for (int i=0;i<g->star_count;i++) {
        int x=g->star_x[i];
        if (g->stars & (1u<<i)) prize(p,213+54*i,104,14);
        else prize(p,x,(int)lab_path_y(g,x),23);
    }
    for (int d=-1;d<=1;d+=2) arrow(p,240+12*d,348,d,RGB(0x176d89));
}

static void starts(const lab_t *g,canvas_t p)
{
    bool again=g->peak_x>0 && !g->rang && g->cue==LAB_HIGHER;
    if (!g->active || again || g->drag) {
        if (fabsf(g->x-91)>10) target(p,91,(int)lab_path_y(g,91));
        if (fabsf(g->x-158)>10) target(p,158,(int)lab_path_y(g,158));
    }
    if (again || (g->level==1 && !g->active && !g->drag && !g->attempts)) {
        int x=again ? 127 : 161,y=again ? 161 : 213,d=again ? -1 : 1;
        line(p,again ? 161 : 127,again ? 213 : 161,x,y,3,RGB(0x168d87));
        line(p,x,y,x+10*d,y-19*d,3,RGB(0x168d87));
        line(p,x,y,x-20*d,y-6*d,3,RGB(0x168d87));
    }
    if (again) {
        for (int j=232;j<g->peak_x-12;j+=19) disk(p,j,(int)lab_path_y(g,j),5,WHITE);
        disk(p,(int)g->peak_x,(int)g->peak_y,9,WHITE);
        disk(p,(int)g->peak_x,(int)g->peak_y,5,RGB(0x168d87));
    }
}

static void ramp(const lab_t *g,canvas_t p)
{
    bool night=g->family.alternate;
    box(p,0,0,480,480,0,night ? RGB(0x6463a4) : RGB(0xcbf2ff));
    if (night) {
        lab_star(p,130,111,11);
        lab_star(p,145,184,7);
        lab_star(p,322,118,13);
        lab_star(p,289,250,9);
    } else if (!g->family.enabled) cloud(p,171,126);
    if (!g->family.enabled) cloud(p,322,83);
    disk(p,76,426,155,RGB(0x95e3c3));
    disk(p,391,441,175,RGB(0xa7edc2));
    box(p,0,338,480,142,0,RGB(0x94e3bb));
    if (g->level<=1) track(p);
    else hills(g,p);
    if (g->family.enabled) {
        family_scene(g,p);
        if (!g->active && !g->held && !g->family.last_peak)
            target(p,158,(int)lab_track_y(158));
    } else starts(g,p);
    line(p,421,103,421,183,3,RGB(0xa66144));
    if (g->rang) {
        line(p,365,194,343,182,4,RGB(0xff9454));
        line(p,380,172,371,153,4,RGB(0xff9454));
        line(p,397,162,396,142,4,RGB(0xff9454));
        lab_star(p,286,236,20);
    }
    int t=(int)(g->elapsed_ms%360);
    int swing=g->rang && g->active ? (abs(t-180)-90)/10 : 0;
    lab_bell(p,421,217,100,swing);
    lab_ball(p,(int)g->x,(int)g->y,g->level<=1 ? 98 : 82);
}

// An empty library still offers a playable local story, even without
// the font or the network. No media identifiers are reserved for this.
void lab_story(uint16_t *p)
{
    lab_t g={.family={.enabled=true,.alternate=true},.x=91,.y=155};
    ramp(&g,p);
    disk(p,58,56,37,WHITE);
    line(p,72,56,40,56,4,INK);
    line(p,40,56,54,42,4,INK);
    line(p,40,56,54,70,4,INK);
    disk(p,424,58,30,RGB(0xffc120));
    disk(p,434,48,28,RGB(0x6463a4));
    box(p,127,397,226,66,30,WHITE);
    for (int i=0;i<21;i++) line(p,156+i,417+i*2/3,156+i,445-i*2/3,1,MINT);
}

static void splash(canvas_t p,int x,int surface,unsigned ms)
{
    int high=520-(int)ms;
    for (int d=-1;d<=1;d+=2) {
        int y=surface-high*(520-high)/1400;
        disk(p,x+d*(42+high/26),y,6,RGB(0x38b8df));
        disk(p,x+d*(48+high/18),y+17,4,WHITE);
    }
}

static void water_item(const lab_t *g,canvas_t p,int i)
{
    if (g->water_y[i]<=0 || g->drag==i+1) return;
    int x=lab_item_x(g,i);
    int y=(int)g->water_y[i],surface=lab_waterline(g,x);
    if (g->splash[i]) splash(p,x,surface,g->splash[i]);
    if (i==1) {
        disk(p,x-15,339,7,RGB(0xbaf7ff));
        disk(p,x+5,316,10,RGB(0xbaf7ff));
        disk(p,x-7,295,4,RGB(0xbaf7ff));
    }
    lab_item(p,i,x,y,i==2 ? 86 : 96);
    for (int n=0;n<g->cargo[i];n++) {
        int h=y-(i==2 ? 48 : 58)-n*26;
        int left=i==2 ? x-20 : x;
        box(p,left-14,h,28,25,5,RGB(0xdc4359));
        box(p,left-14,h,28,21,5,RGB(0xff7868));
        disk(p,left,h+10,4,CREAM);
    }
    if (i!=1 && y>=surface-20 && y<=surface+46) {
        line(p,x-40,surface+16,x+32,surface+16,3,RGB(0xd1fbff));
        line(p,x-17,surface+29,x+44,surface+29,3,RGB(0xd1fbff));
    }
}

static void water(const lab_t *g,canvas_t p)
{
    int sky=RGB(0xd8f5f6),edge=RGB(0x227699);
    box(p,0,0,480,480,0,sky);
    box(p,11,232,458,220,46,edge);
    box(p,21,201,438,241,37,sky);
    box(p,10,219,460,23,0,sky);
    box(p,19,103,442,115,34,WHITE);
    line(p,16,242,16,269,5,edge);
    line(p,464,242,464,269,5,edge);
    box(p,22,303,437,75,0,RGB(0x4fcdeb));
    for (int x=22;x<459;x++) {
        int k=(x-22)%148;
        int wave=k<74 ? -10+(k-37)*(k-37)/136 : 10-(k-111)*(k-111)/136;
        int lip=lab_waterline(g,x)+wave;
        box(p,x,lip,1,303-lip,0,RGB(0x4fcdeb));
    }
    box(p,21,346,438,96,37,RGB(0x36b4df));
    for (int i=0;i<3;i++) {
        int x=i==0 ? 101 : i==1 ? 240 : 377;
        int item=g->tray[i];
        lab_item(p,item,x,160,item==2 ? 83 : 96);
        if (g->level>1 && item==g->target_item) {
            for (int n=0;n<g->level-1;n++) prize(p,x+44,126+n*31,15);
            if (g->water_y[item] && g->cargo[item]<g->level-1) {
                disk(p,x+43,192,15,RGB(0x10b69e));
                line(p,x+36,192,x+50,192,2,WHITE);
                line(p,x+43,185,x+43,199,2,WHITE);
            }
        }
        water_item(g,p,i);
    }
    if (g->drag) lab_item(p,g->drag-1,g->last_x,g->last_y,100);
}

static void balance(const lab_t *g,canvas_t p)
{
    box(p,0,0,480,480,0,RGB(0xffefd2));
    disk(p,94,469,160,RGB(0xa5e8c4));
    disk(p,370,461,140,RGB(0x8fd8b0));
    box(p,0,383,480,97,0,RGB(0x98dfb6));
    box(p,150,333,180,20,10,RGB(0x7bc79b));
    lab_beam(p,g,false);
    if (g->family.enabled) {
        arrow(p,369,136,1,RGB(0xf48348));
        arrow(p,369,136,-1,RGB(0xf48348));
    } else if (g->level>=2 && !g->solved) {
        int side=g->moving_side;
        int moment=g->blocks[1-side]*g->arm[1-side]-g->blocks[side]*g->arm[side];
        int dir=(moment>0)==side ? 1 : -1;
        if (moment) arrow(p,side ? 340 : 140,108,dir,RGB(0xf48348));
    }
    if (g->solved) {
        lab_star(p,198,141,18);
        lab_star(p,277,120,15);
    }
}

// Fit the complete projection between the sound and Next touch targets,
// using the same uniform image scale for the clue and the moving shadow.
enum { WALL_Y=235 };

static int on_wall(int h) { return h*9/10; }

static void outline(const lab_t *g,canvas_t p)
{
    // One half of the rabbit silhouette, mirrored to avoid a full mask.
    static const int8_t shape[][2]={
        {0,-30},{10,-30},{9,-44},{11,-62},{17,-73},{26,-76},{34,-70},{36,-61},
        {30,-40},{26,-25},{36,-14},{39,2},{37,17},{28,29},{23,33},{30,45},
        {29,56},{37,61},{39,68},{31,74},{18,75},{0,73}
    };
    int h=on_wall(g->target_height);
    int color=g->solved ? RGB(0x10b69e) : RGB(0xf48348);
    for (int d=-1;d<=1;d+=2) {
        int x=381,y=WALL_Y-30*h/150;
        for (unsigned j=1;j<sizeof(shape)/sizeof(shape[0]);j++) {
            int u=381+shape[j][0]*d*h/150,v=WALL_Y+shape[j][1]*h/150;
            int n=1+(abs(x-u)+abs(y-v))/13;
            for (int i=0;i<n;i++) disk(p,x+(u-x)*i/n,y+(v-y)*i/n,3,color);
            x=u;
            y=v;
        }
    }
}

static void shadow(const lab_t *g,canvas_t p)
{
    box(p,0,0,480,480,0,RGB(0x554c8d));
    box(p,0,352,480,128,0,RGB(0x3c386b));
    lab_star(p,162,84,10);
    lab_star(p,51,137,9);
    lab_star(p,298,45,8);
    for (int j=0;j<164;j++) {
        int x=106+(j<25 ? 0 : ((j-24)*275+138)/139);
        box(p,x,249-j,381-x,1,0,RGB(0xf9df90));
        box(p,x,250+j,381-x,1,0,RGB(0xf9df90));
    }
    box(p,282,85,190,330,82,RGB(0xfff5bc));
    lab_bunny(p,381,WALL_Y,on_wall(g->shadow_height),RGB(0x594678));
    if (g->target_height) outline(g,p);
    lab_torch(p,62,250,73);
    lab_bunny(p,g->rabbit_x,250,114,RGB(0xfff7ec));
    int x=g->rabbit_x>246 ? 246 : g->rabbit_x;
    line(p,x-53,337,x+53,337,4,RGB(0xf48348));
    for (int d=-1;d<=1;d+=2) {
        line(p,x+53*d,337,x+39*d,324,4,RGB(0xf48348));
        line(p,x+53*d,337,x+39*d,350,4,RGB(0xf48348));
    }
}

void lab_draw(const lab_t *g,uint16_t *pixels)
{
    if (g->picker) picker(g,pixels);
    else if (advanced(g)) experiments[g->page].draw(g,pixels);
    else switch (g->page) {
    case LAB_MENU: menu(pixels); discoveries(g,pixels); break;
    case LAB_ENGINEER: break;
    case LAB_BALL: ramp(g,pixels); break;
    case LAB_WATER: water(g,pixels); break;
    case LAB_BALANCE: balance(g,pixels); break;
    case LAB_SHADOW: shadow(g,pixels); break;
    }
    controls(g,pixels);
    if (g->hint) {
        box(pixels,25,127,430,210,32,INK);
        box(pixels,30,122,420,210,32,WHITE);
        disk(pixels,240,147,15,SUN);
        line(pixels,233,167,247,167,3,GOLD);
        line(pixels,228,296,237,305,4,GREEN);
        line(pixels,237,305,254,287,4,GREEN);
    }
}
