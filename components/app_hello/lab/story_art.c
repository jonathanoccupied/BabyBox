// SPDX-License-Identifier: Apache-2.0
#include "../reading/drawing.h"

// 480 x 480, RGB565. Shapes share their silhouettes between the stage and
// the picture choices. Keep all work in the caller's single frame buffer.
enum {
    PLUM=RGB(0x532e54), HONEY=RGB(0xffd54f), PEACH=RGB(0xffab64),
    TEAL=RGB(0x22768e), FOAM=RGB(0xb9f7f6), SCARLET=RGB(0xe74d54),
    BARK=RGB(0x83414b), NIGHT=RGB(0x182b56), LIGHT=RGB(0xfff9bf)
};

static int swell(unsigned t)
{
    static const signed char motion[]={0,1,2,3,3,3,2,1,0,-1,-2,-3,-3,-3,-2,-1};
    return motion[t%16];
}

static int mix(int a,int b,int n)
{
    // Expand into three non-overlapping fixed point lanes, 0 <= n <= 32.
    unsigned l=((unsigned)a|(unsigned)a<<16)&0x07e0f81f;
    unsigned r=((unsigned)b|(unsigned)b<<16)&0x07e0f81f;
    unsigned c=((l*(32u-n)+r*n)>>5)&0x07e0f81f;
    return (int)((c|c>>16)&65535);
}

static void halo(canvas_t p,int x,int y,int radius,int opacity)
{
    // Only used around inset lanterns, well inside the display.
    int area=radius*radius;
    for (int j=-radius;j<=radius;j++) for (int i=-radius;i<=radius;i++) {
        int f=area-i*i-j*j;
        if (f<=0) continue;
        int a=f*opacity/area;
        int pos=(y+j)*480+x+i;
        p[pos]=mix(p[pos],LIGHT,a*a/opacity);
    }
}

static void oval(canvas_t p,int x,int y,int rx,int ry,int c)
{
    int d=rx;
    for (int i=0;i<=ry;i++) {
        while (d*d*ry*ry+i*i*rx*rx>rx*rx*ry*ry) --d;
        box(p,x-d,y+i,2*d+1,1,0,c);
        if (i) box(p,x-d,y-i,2*d+1,1,0,c);
    }
}

static void tri(canvas_t p,int x,int y,int u,int v,int a,int b,int color)
{
    if (y>v) { int q=y;y=v;v=q; q=x;x=u;u=q; }
    if (v>b) { int q=v;v=b;b=q; q=u;u=a;a=q; }
    if (y>v) { int q=y;y=v;v=q; q=x;x=u;u=q; }
    if (y==b) return;
    for (int row=y;row<=b;row++) {
        int left=x+(a-x)*(row-y)/(b-y);
        int right=row<v ? x+(u-x)*(row-y)/(v-y) :
                   v<b ? u+(a-u)*(row-v)/(b-v) : u;
        if (left>right) { int q=left;left=right;right=q; }
        box(p,left,row,right-left+1,1,0,color);
    }
}

static void glint(canvas_t p,int x,int y,int r,int c)
{
    line(p,x-r+2,y,x+r-2,y,1,c);
    line(p,x,y-r,x,y+r,1,c);
    disk(p,x,y,r/2,c);
}

static void moon(canvas_t p,int x,int y)
{
    for (int j=-26;j<=26;j++) for (int i=-26;i<=26;i++)
        if (i*i+j*j<=26*26 && (i-11)*(i-11)+(j+9)*(j+9)>23*23)
            p[(y+j)*480+x+i]=LIGHT;
    glint(p,x+15,y-10,6,HONEY);
}

static void pine(canvas_t p,int x,int y,int h,int c)
{
    for (int i=0;i<3;i++) {
        int r=h*(i+3)/19;
        int a=y-h+h*i/4;
        tri(p,x,a,x-r,a+h/2,x+r,a+h/2,c);
    }
}

static void horizon(canvas_t p,int start,int end,int a,int b)
{
    // Interpolate in 8-bit colour. A 2x2 dither softens the 565 steps.
    for (int y=start;y<end;y++) {
        int t=(y-start)*256/(end-start);
        int r=(((a>>16)&255)*(256-t)+((b>>16)&255)*t)/256;
        int g=(((a>>8)&255)*(256-t)+((b>>8)&255)*t)/256;
        int blue=((a&255)*(256-t)+(b&255)*t)/256;
        uint16_t pair[2];
        for (int i=0;i<2;i++) {
            int d=(y&1) ? 6-i*4:i*4;
            int red=r<248 ? r+d:r;
            int green=g<252 ? g+d/2:g;
            int sky=blue<248 ? blue+d:blue;
            pair[i]=RGB((red<<16)|(green<<8)|sky);
        }
        for (int x=0;x<480;x++) p[480*y+x]=pair[x&1];
    }
}

static void dusk(canvas_t p,unsigned frame)
{
    static const int stops[][2]={
        {0,0x17204d},{79,0x383b80},{145,0x9669af},{197,0xffaf96},
        {198,0x6dacc8},{237,0x347aae},{284,0x182b56},
        {335,0x193462},{480,0x122346}
    };
    for (unsigned j=1;j<sizeof(stops)/sizeof(*stops);j++)
        horizon(p,stops[j-1][0],stops[j][0],stops[j-1][1],stops[j][1]);
    int t=swell(frame);
    halo(p,76,117,54+t,13);
    moon(p,76,117);
    for (int i=0;i<36;i++) {
        int x=(173*i+21)%480,y=11+(i*83)%136;
        if ((x<137 && y>64) || (x>377 && y<79) || (x>106 && x<370 && y<75)) continue;
        if (i%4==0) glint(p,x,y,5+swell(frame+i)/2,LIGHT);
        else disk(p,x,y,1+(i%3==0),i%2 ? LIGHT:FOAM);
    }
    for (int i=0;i<5;i++) {
        int x=36+107*i,top=140+(i*19)%27;
        tri(p,x-119,198,x,top,x+132,198,RGB(0x67568f));
        tri(p,x,top,x+132,198,x+57,198,RGB(0x7b5e95));
    }
    tri(p,0,141,0,200,189,200,RGB(0x344777));
    tri(p,480,126,480,200,243,200,RGB(0x344777));
    for (int i=0;i<11;i++) {
        int n=(i%2 ? 480-i*9 : i*9);
        pine(p,n,202,77-i*4,NIGHT);
    }
    tri(p,0,178,0,220,147,220,NIGHT);
    for (int i=0;i<20;i++) {
        int x=(i*137+53)%480+swell(frame+i),y=203+(i*19)%63;
        if (y>220 || x>147) line(p,x,y,x+12+i%4*7,y,1,i%3 ? RGB(0x79b9d6):FOAM);
    }
}

static void sparkle_path(canvas_t p,int x,unsigned frame)
{
    for (int i=0;i<10;i++) {
        int w=10+(i*19)%37,dx=x+swell(frame+i)*3;
        line(p,dx-w,205+i*7,dx+w,205+i*7,1+i%2,i%2 ? HONEY:LIGHT);
    }
}

static void tower(canvas_t p,int x,int y,bool big,bool lit)
{
    int w=big ? 25:16,h=big ? 69:41;
    int top=y-h,roof=top-w;
    tri(p,x-w,y,x-w/2,top,x+w,y,CREAM);
    tri(p,x+w,y,x+w/2,top,x-w/2,top,CREAM);
    tri(p,x+w,y,x+w/2,top,x+w/4,y,RGB(0xeeb8a7));
    box(p,x-w*3/4,top+h/4,w*3/2,h/5,1,SCARLET);
    box(p,x-w/4,y-h/3,w/2,h/3+1,w/4,PLUM);
    box(p,x-w*3/4,roof,w*3/2,w,2,PLUM);
    box(p,x-w*3/4+4,roof+2,w*3/2-8,w-5,2,lit ? HONEY:TEAL);
    if (lit) disk(p,x,roof+w/2,w/4,LIGHT);
    tri(p,x-w,roof,x,roof-w*3/4,x+w,roof,SCARLET);
    disk(p,x,roof-w*3/4,3,BARK);
    line(p,x-w,top,x+w,top,3,BARK);
    line(p,x-w-5,y,x+w+5,y,3,TEAL);
}

static void duck(canvas_t p,int x,int y,bool happy)
{
    tri(p,x+13,y+7,x+42,y-5,x+32,y+19,SUN);
    oval(p,x+8,y+12,30,18,HONEY);
    oval(p,x+11,y+12,15,9,RGB(0xffec95));
    disk(p,x-12,y-8,22,SUN);
    disk(p,x-12,y-10,21,HONEY);
    line(p,x-11,y-29,x-14,y-34,2,SUN);
    line(p,x-11,y-29,x-6,y-34,2,SUN);
    oval(p,x-35,y-4,10,5,RGB(0xf07337));
    oval(p,x-8,y-3,6,3,PEACH);
    if (happy) {
        line(p,x-25,y-10,x-21,y-14,2,PLUM);
        line(p,x-21,y-14,x-17,y-10,2,PLUM);
    } else {
        disk(p,x-21,y-12,4,PLUM);
        disk(p,x-20,y-13,1,WHITE);
    }
}

static void nest(canvas_t p,int x,int y)
{
    oval(p,x,y,53,18,BARK);
    for (int d=-1;d<=1;d+=2) {
        line(p,x,y+9,x+d*49,y-6,3,PEACH);
        line(p,x+d*7,y+15,x+d*37,y+8,2,GOLD);
        line(p,x,y,x+d*38,y-10,2,GOLD);
    }
}

static void shore(canvas_t p,unsigned stage,unsigned path,unsigned frame)
{
    int n=swell(frame);
    bool end=stage==4,lit=end && !(path&8);
    oval(p,427,206,109,19,NIGHT);
    pine(p,476,200,102,NIGHT);
    if (path&1) {
        for (int i=0;i<7;i++) {
            int x=i<3 ? 328+i*9:418+i*6;
            int y=166+(i*27)%35;
            line(p,x,211,x+n-6,y,3,GREEN);
            line(p,x+n-6,y,x+n-8,y-12,4,PEACH);
        }
        if (lit) halo(p,382,161,74,21);
        // Keep the nest empty until the star has lit the way home.
        int step=!end || frame<=8 ? 0:frame>=22 ? 14:(int)frame-8;
        int x=389+(14-step)*(2+n)/3;
        int y=236-6*step+n*(14-step)/14;
        if (step<9) nest(p,384,182);
        duck(p,x,y,step>7);
        if (step>=9) nest(p,384,182);
        if (!step) {
            line(p,x-31,y+25,x+48,y+25,1,FOAM);
            line(p,x-16,y+31,x+25,y+31,1,FOAM);
        }
    } else {
        if (lit) {
            for (int x=156;x<389;x++) {
                int h=8+(389-x)/6;
                for (int y=125-h;y<125+h;y++) {
                    int k=y*480+x;
                    p[k]=mix(p[k],HONEY,(x-156)/12);
                }
            }
        }
        tower(p,389,207,true,lit);
    }
}

static void star(canvas_t p,int x,int y,int r,unsigned frame,bool reflection)
{
    static const signed char points[][2]={
        {0,-32},{10,-11},{32,-8},{16,8},{20,28},
        {0,19},{-20,28},{-16,8},{-32,-8},{-10,-11},{0,-32}
    };
    int scale=reflection ? -r:r;
    halo(p,x,y,r+20+swell(frame),21);
    for (int i=0;i<10;i++) {
        int a=x+r*points[i][0]/32,b=y+scale*points[i][1]/32;
        int u=x+r*points[i+1][0]/32,v=y+scale*points[i+1][1]/32;
        line(p,a,b,u,v,reflection ? 1:3,LIGHT);
        tri(p,x,y,a,b,u,v,i>=3 && i<=6 ? HONEY:RGB(0xffe774));
    }
    if (reflection) return;
    for (int d=-1;d<=1;d+=2) {
        int ex=x+d*r/4;
        if (frame%41==12) line(p,ex-2,y-2,ex+2,y-2,1,PLUM);
        else {
            disk(p,ex,y-2,3,PLUM);
            p[(y-3)*480+ex+1]=WHITE;
        }
        oval(p,x+d*r*2/5,y+4,4,2,CORAL);
        line(p,x+d*4,y+4,x,y+7,1,PLUM);
    }
}

static void boat(canvas_t p,int x,int y,int roll)
{
    oval(p,x,y+7,64,5,RGB(0x275682));
    tri(p,x-57,y,x-4,y-53,x+58,y,CREAM);
    tri(p,x-5,y-53,x+5,y,x+59,y,RGB(0xffd198));
    tri(p,x-83,y-45+roll,x+48,y,x-48,y,RGB(0xfa7761));
    tri(p,x+83,y-50-roll,x-48,y,x+48,y,RGB(0xffbb78));
    tri(p,x+83,y-50-roll,x-48,y,x+16,y-9,CREAM);
    line(p,x-47,y+7,x+31,y+7,1,FOAM);
    line(p,x+43,y+7,x+59,y+7,1,FOAM);
}

static void wind(canvas_t p,int x,int y,int c)
{
    for (int d=-1;d<=1;d+=2) {
        int a=x+(d==1 ? 5:25);
        line(p,x-54,y+d*6,a,y+d*6,3,c);
        line(p,a,y+d*6,a+12,y+d*12,3,c);
        line(p,a+12,y+d*12,a+12,y+d*23,3,c);
        line(p,a+12,y+d*23,a+4,y+d*28,3,c);
        line(p,a+4,y+d*28,a-6,y+d*27,3,c);
        line(p,a-6,y+d*27,a-10,y+d*20,3,c);
    }
    line(p,x-35,y-19,x-20,y-19,2,c);
}

static void mist(canvas_t p,int x,int y)
{
    disk(p,x-21,y-7,15,RGB(0x9abbd6));
    disk(p,x+10,y-10,22,RGB(0x9abbd6));
    box(p,x-51,y-9,106,14,7,RGB(0xaccfe3));
    box(p,x-33,y+10,79,9,4,RGB(0x77a8c5));
    box(p,x-43,y+24,58,7,3,TEAL);
}

static void fish(canvas_t p,int x,int y)
{
    tri(p,x-48,y-17,x-14,y,x-48,y+18,SCARLET);
    tri(p,x-11,y,x-13,y-29,x+14,y-9,SCARLET);
    oval(p,x+5,y,33,21,SCARLET);
    oval(p,x+5,y-3,32,17,CORAL);
    tri(p,x-18,y+10,x+1,y,x-19,y-5,RGB(0xffc374));
    disk(p,x+21,y-5,7,CREAM);
    disk(p,x+23,y-5,4,PLUM);
    disk(p,x+43,y-18,4,RGB(0x7ed4db));
    disk(p,x+50,y-28,3,TEAL);
}

static void leaf(canvas_t p,int x,int y)
{
    oval(p,x,y,23,26,GREEN);
    tri(p,x-27,y-35,x-22,y+5,x+16,y-18,GREEN);
    tri(p,x+27,y+28,x-13,y+19,x+22,y-7,GREEN);
    tri(p,x-27,y-35,x+25,y+27,x+17,y-17,RGB(0x7ed55e));
    line(p,x+31,y+33,x-16,y-22,2,RGB(0xf2fa94));
    line(p,x+8,y+5,x+8,y-10,2,RGB(0xf2fa94));
    line(p,x-2,y-4,x-14,y-6,2,RGB(0xf2fa94));
}

static void bell(canvas_t p,int x,int y)
{
    disk(p,x,y-26,8,BARK);
    disk(p,x,y+22,8,BARK);
    disk(p,x,y-4,22,GOLD);
    box(p,x-22,y-2,45,22,2,GOLD);
    disk(p,x-2,y-5,18,HONEY);
    box(p,x-20,y-5,36,23,2,HONEY);
    line(p,x-27,y+19,x+27,y+19,5,RGB(0xd77734));
    line(p,x-14,y-7,x-11,y-13,3,LIGHT);
    for (int d=-1;d<=1;d+=2) {
        line(p,x+d*32,y-8,x+d*43,y-16,2,CORAL);
        line(p,x+d*33,y+3,x+d*46,y+4,2,CORAL);
    }
}

static void firefly(canvas_t p,int x,int y)
{
    oval(p,x-14,y-6,10,7,FOAM);
    oval(p,x+14,y-6,10,7,FOAM);
    disk(p,x,y+6,12,HONEY);
    disk(p,x,y+6,8,LIGHT);
    disk(p,x,y-11,10,PLUM);
    for (int d=-1;d<=1;d+=2) {
        line(p,x+d*5,y-17,x+d*10,y-24,1,PLUM);
        disk(p,x+d*10,y-24,2,PLUM);
        disk(p,x+d*4,y-12,2,WHITE);
    }
}

static void helper(canvas_t p,int x,int y,unsigned path,unsigned frame,bool card)
{
    int n=swell(frame);
    if (path&2) {
        if (path&4) {
            if (card) oval(p,x,y,56,34,NIGHT);
            else halo(p,x,y,42,19);
            firefly(p,x,y);
            for (int i=-1;i<=1;i+=2) glint(p,x+i*36,y+i*6+n,6,HONEY);
        } else bell(p,x,y);
    } else if (path&4) fish(p,x,y);
    else leaf(p,x,y);
}

static void choice(canvas_t p,unsigned stage,unsigned path,int i,bool down)
{
    int x=i ? 353:127,y=381,left=i ? 251:24;
    box(p,left,339,206,128,28,RGB(0x0e1c40));
    box(p,left,334,206,128,28,down ? GOLD:CREAM);
    if (down) box(p,left+7,341,192,114,22,CREAM);
    if (stage==0 || (stage==3 && !i)) {
        if (stage==0 ? i:(int)(path&1)) {
            duck(p,x,y-2,false);
            if (stage==3) nest(p,x,y+19);
        } else {
            disk(p,x,y,37,RGB(0xafdfe9));
            tower(p,x,y+31,false,true);
        }
    } else if (stage==1) {
        if (i) mist(p,x,y);
        else wind(p,x+7,y,TEAL);
    } else if (stage==2) helper(p,x,y,(path&2)|(i<<2),0,true);
    else if (stage==3) {
        disk(p,x,y,37,NIGHT);
        moon(p,x-3,y+2);
    } else if (i) {
        disk(p,x,y,33,TEAL);
        disk(p,x,y,24,CREAM);
        box(p,x-40,y-32,30,23,0,CREAM);
        tri(p,x-39,y-24,x-13,y-24,x-13,y,TEAL);
        tri(p,x-6,y-14,x-6,y+14,x+15,y,CORAL);
    } else {
        for (int d=-1;d<=1;d+=2) {
            int row=y-d*14,c=d>0 ? TEAL:SCARLET;
            line(p,x-34*d,row,x+24*d,row,5,c);
            tri(p,x+41*d,row,x+17*d,row-15,x+17*d,row+15,c);
        }
    }
}

static void passenger(canvas_t pixels,int x,int y,unsigned stage,unsigned path,unsigned frame)
{
    int n=swell(frame),m=swell(frame+4);
    int sx=x-12,sy=y-76+m,r=31;
    if (!stage) {
        for (int i=0;i<5;i++) {
            int j=5-i;
            glint(pixels,sx+28+j*25,sy-24-j*9,4+swell(frame+i)/2,LIGHT);
        }
        if (frame<9) {
            int remaining=9-(int)frame;
            sx+=remaining*12;
            sy-=remaining*6;
        }
    } else if (stage==4) {
        int tx=(path&8) ? 155:(path&1) ? 352:389;
        int ty=(path&8) ? 116:(path&1) ? 174:121;
        int f=frame<12 ? (int)frame:12;
        sx+=(tx-sx)*f/12;
        sy+=(ty+n-sy)*f/12-f*(12-f)/2;
        r-=f/2;
        for (int i=-1;i<=1;i+=2) glint(pixels,sx+i*39,sy+i*15,5+m/2,LIGHT);
    }
    star(pixels,sx,sy,r,frame,false);
}

void story_art(uint16_t *pixels,unsigned stage,unsigned path,unsigned frame,int pressed)
{
    int n=swell(frame),m=swell(frame+4);
    int x=stage==0 ? 231:stage==1 ? 140:stage==2 ? 157:195;
    if (stage==3 && (path&6)==4 && frame<10) x-=10-(int)frame;
    int y=246+n;
    dusk(pixels,frame);
    if (stage) shore(pixels,stage,path,frame);
    if (stage==2) {
        if (path&2) {
            for (int i=0;i<4;i++) mist(pixels,228+79*i+n*3,144+i%2*44);
        } else {
            wind(pixels,231+m*4,120,FOAM);
            wind(pixels,304+n*4,174,FOAM);
        }
    }
    if (stage==3) {
        bool is_fish=(path&6)==4;
        if (!(path&6)) {
            line(pixels,x+39,y-23,x+39,y-123,3,BARK);
            line(pixels,x+39,y-121,255+m,140+n,2,BARK);
        }
        if ((path&6)==2) {
            line(pixels,x+39,y-23,x+39,y-140,3,BARK);
            line(pixels,x+39,y-140,264+m,106+n,3,BARK);
            line(pixels,264+m,106+n,264+m,121+n,2,BARK);
        }
        int a=is_fish ? x-95:264+m;
        helper(pixels,a,is_fish ? 239+m:147+n,path,frame,false);
    }
    if (stage==4 && (path&8) && frame>=8) {
        if (path&1) {
            star(pixels,303+m,244+n,18,frame,true);
            line(pixels,272+m,244,308+m,244,1,FOAM);
            line(pixels,298+n,253,331+n,253,1,FOAM);
        } else sparkle_path(pixels,296,frame);
    }
    boat(pixels,x,y,stage==2 ? 3*m:m);
    passenger(pixels,x,y,stage,path,frame);
    for (int i=0;i<2;i++) choice(pixels,stage,path,i,pressed==i);
}
