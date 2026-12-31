// SPDX-License-Identifier: Apache-2.0
// Offline orthographic renderer. Depth-tested ellipsoids, short plush fibres and
// tiny glass eyes share one light rig. No textures, network or runtime 3D engine.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>
#include <jpeglib.h>
#include <png.h>

namespace {
using std::max;
using std::min;
constexpr int scale=3, side=480*scale;
constexpr float pi=3.14159265f;
struct V {
    float x,y,z;
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float s)const{return {x*s,y*s,z*s};}
    V operator*(V s)const{return {x*s.x,y*s.y,z*s.z};}
    V operator/(V s)const{return {x/s.x,y/s.y,z/s.z};}
};
float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V norm(V a){return a*(1/std::sqrt(dot(a,a)+1e-10f));}
V mix(V a,V b,float t){return a+(b-a)*t;}
float sat(float x){return std::clamp(x,0.f,1.f);}
float square(float f){return f*f;}
V rgb(int c){return {float(c>>16),float((c>>8)&255),float(c&255)};}
struct M {
    V x,y,z;
    V apply(V p)const{return x*p.x+y*p.y+z*p.z;}
    V back(V p)const{return {dot(p,x),dot(p,y),dot(p,z)};}
};
M turn(float roll=0,float yaw=0,float pitch=0){
    float r=cosf(roll),s=sinf(roll),t=cosf(yaw),u=sinf(yaw),v=cosf(pitch),w=sinf(pitch);
    return {{r*t,s*t,-u},{r*u*w-s*v,s*u*w+r*v,t*w},{r*u*v+s*w,s*u*v-r*w,t*v}};
}
uint32_t seed=42;
float rnd(){
    seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
    return float(seed>>8)/16777216.f;
}
std::vector<V> image(side*side);
std::vector<float> depth(side*side);
V light=norm({-.55f,-.76f,.60f});
V sky;
#include "motion.h"
struct Body {
    V p,r,col;
    M m;
    float fur;
    int material;
};
std::vector<Body> bodies;
enum {FABRIC,GLASS,NOSE,KNIT,MATTE,GLINT,BLUSH,MOUTH};
void add(V p,V radii,int color,float fur=0,M m=turn(),int material=FABRIC){
    bodies.push_back({p,radii,rgb(color),m,fur,material});
}
inline void pixel(int x,int y,float z,V c){
    if(unsigned(x)>=side||unsigned(y)>=side)return;
    int n=y*side+x;
    if(depth[n]<z){depth[n]=z;image[n]=c;}
}
V shade(const Body &b,V p,V n,V uv){
    float d=dot(n,light),rim=1-sat(n.z);
    float fill=.79f+.28f*d+.08f*sat(-n.y)+.16f*rim*rim;
    float ao=1;
    for(const Body &o:bodies){
        if(&o==&b || o.r.x<8 || o.p.z+o.r.z<p.z-6) continue;
        float dist=dot(p-o.p,p-o.p);
        if(dist>square(max(o.r.x,o.r.y)*1.5f+12))continue;
        V local=o.m.back(p-o.p)/o.r;
        float edge=(sqrtf(dot(local,local))-1)*min(o.r.x,o.r.y);
        float scale=std::min(18.f,o.r.x*.35f);
        float over=sat((o.p.z+o.r.z-p.z+1)/8);
        ao*=1-.32f*sat(1-edge/scale)*over;
    }
    V c=b.col * V{fill+.045f,fill,fill-.02f};
    if(b.material==GLINT)return b.col;
    if(b.material==BLUSH)return b.col*(.94f+.08f*d);
    if(b.material==GLASS){
        V h=norm({-.39f,-.48f,1});
        float spec=powf(sat(dot(h,n)),60);
        c=mix(rgb(0x201117),rgb(0x78381b),sat(n.y)*.78f);
        c=mix(c,rgb(0x766070),sat(-n.y-.26f));
        c=c+rgb(0xccbbad)*spec+sky*(.25f*rim*rim);
        return c;
    }
    if(b.material==NOSE)c=c+rgb(0x894c43)*powf(sat(dot(norm({-.25f,-.47f,1}),n)),14);
    if(b.material==KNIT){
        float s=sinf(p.x*1.25f+.7f*sinf(p.y*1.15f));
        float k=cosf(p.y*1.3f+.8f*sinf(p.x*1.25f));
        c=c*(1+.07f*s+.06f*k);
    }
    if(b.material==MOUTH)return b.col*(.78f+.24f*uv.y);
    return c*ao + V{25,14,8}*powf(sat(-n.x*.2f-n.y*.45f+rim*.89f),3);
}
void solid(const Body &b){
    float radius=max(max(b.r.x,b.r.y),b.r.z);
    V ray=b.m.back({0,0,1})/b.r;
    float rr=dot(ray,ray);
    for(int y=max(0,int((b.p.y-radius)*scale));y<min(side,int((b.p.y+radius)*scale)+1);++y)
    for(int x=max(0,int((b.p.x-radius)*scale));x<min(side,int((b.p.x+radius)*scale)+1);++x){
        V local={x/float(scale)-b.p.x,y/float(scale)-b.p.y,0};
        V e=b.m.back(local)/b.r;
        float t=dot(ray,e);
        float disc=t*t-rr*(dot(e,e)-1);
        if(disc<=0) continue;
        local.z=(sqrtf(disc)-t)/rr;
        V p=b.p+local;
        if(depth[y*side+x]>=p.z) continue;
        V uv=e+ray*local.z;
        V n=norm(b.m.apply(uv/b.r));
        pixel(x,y,p.z,shade(b,p,n,uv));
    }
}
void plush(const Body &b,int id){
    if(b.fur<=0)return;
    seed=827399u+98947u*id;
    int roots=int((b.r.x*b.r.y+b.r.z*(b.r.x+b.r.y))*8);
    for(int i=0;i<roots;i++){
        float nz=2*rnd()-1,a=2*pi*rnd(),r=sqrtf(1-nz*nz);
        V uv={r*cosf(a),r*sinf(a),nz};
        V n=norm(b.m.apply(uv/b.r));
        float len=b.fur*(.5f+1.15f*rnd()),v=.85f+.32f*rnd();
        float swirl=sinf(uv.x*23+uv.y*11)*.35f;
        V tangent={rnd()-.5f+swirl,rnd()-.15f,rnd()-.35f};
        if(n.z<-.28f) continue;
        V p=b.p+b.m.apply(uv*b.r);
        V dir=norm(n*.68f+tangent)*len;
        V c=shade(b,p,n,uv)*v;
        float bend=.3f*len;
        int steps=2+int(len*scale*1.5f);
        for(int j=0;j<=steps;j++){
            float t=float(j)/steps;
            V q=p+dir*t;
            q.y+=bend*t*t;
            V shade=c*(.92f+.14f*t)+V{8,5,1}*t;
            pixel(int(q.x*scale),int(q.y*scale),q.z,shade);
        }
    }
}
void background(const Gesture &g){
    float phase=g.phase;
    V top=g.palette(0xff9154,0x2ecbbc,0x7784e8);
    sky=g.palette(0xffe8a9,0xd6fff2,0xfee7f9);
    for(int y=0;y<side;y++) for(int x=0;x<side;x++){
        float X=x/float(scale),Y=y/float(scale);
        float glow=sat(1-square((X-201)/320)-square((Y-205)/285));
        V c=mix(top,sky,sat(Y/570+.45f*glow));
        for(auto v:std::initializer_list<V>{{24,154,24},{399,63,17},{106,30,14},{439,302,29},
                                   {86,451,48},{462,112,33},{20,380,31},{370,410,47}}){
            float r=sqrtf(square(X-v.x)+square(Y-v.y+phase*7));
            c=mix(c,rgb(0xfffdeb),.26f*sat((v.z-r)*.14f+.5f));
        }
        for(auto v:std::initializer_list<V>{{44,191,15},{433,166,16},{354,34,9},{129,66,10},{420,399,11}}){
            float u=fabsf(X-v.x),v1=fabsf(Y-v.y+phase*4);
            float k=square(sqrtf(u)+sqrtf(.76f*v1));
            c=mix(c,rgb(0xffffef),sat((v.z-k)*.6f)*.91f);
        }
        float hill=Y-408+27*cosf((X+66)*.012f);
        c=mix(c,sky,sat(hill/18)*.48f);
        image[y*side+x]=c;
    }
}
void cub(const Gesture &g){
    float phase=g.phase,blink=g.blink,mouth=g.mouth;
    float tilt=g.between(-.022f,.19f+phase*.09f,-.116f-phase*.049f)+mouth*.029f;
    float yaw=g.between(0,-.155f,.135f);
    float pitch=g.between(-.014f,-.014f,.09f+phase*.04f)+mouth*.026f;
    float breath=phase*3.5f+2.5f*mouth;
    V H={240-10*g.listen,214.f-breath-4.5f*mouth+3*g.lift,0};
    M m=turn(tilt,yaw,pitch);

    auto face=[&](V center,V r,int color,float fur,int type=FABRIC){
        add(H+m.apply(center),r,color,fur,m,type);};
    constexpr int honey=0xe99a54,cream=0xffdfa7, dark=0x652f20;
    background(g);
    // Belly, bib and the ribbed rolled collar are separate solids.
    add({239,457-breath,-37},{135,151,94},0xd28542,3.6f);
    add({239,477-breath,18},{87,101,54},cream,2.6f);
    int scarf=0x198c9e;
    add({239,356-breath,25},{117,41,72},scarf,.4f,turn(.05f),KNIT);
    add({174,414-breath,69},{32,75,22},0x1599a3,.5f,turn(.29f),KNIT);
    add({186,371-breath,83},{38,31,27},0x40c5c2,.5f,turn(-.36f),KNIT);
    add({238,349-breath,28},{122,29,80},0x39bdb9,.6f,turn(-.06f),KNIT);
    for(int s:{-1,1}){
        face({s*112.f,-97,-22},{58,58,41},0xd98844,3.6f);
        face({s*112.f,-98,4},{42,42,23},0x994c2d,2.2f);
        face({s*112.f,-96,10},{34,34,20},0xf6926d,1.5f);
    }
    face({0,0,0},{154,137,115},honey,3.85f);
    face({0,38,6},{154,102,102},0xe8954a,3.6f);
    for(int s:{-1,1}){
        face({s*95.f,27,74},{27,16,12},0xf58965,1.6f,BLUSH);
        face({s*62.f,-63-6*mouth,99},{15,5.6f,6},0x945331,1.3f);
        V eye={s*60.f+4*g.think,-19.f-8*g.think,106.f};
        if(blink<1){
            float h=1-blink;
            face(eye,{20.f,23*h,14*h},0x2e1613,.2f,GLASS);
            face(eye+V{-6,-7*h,13*h},{5,5*h,2},0xfffff1,0,GLINT);
            face(eye+V{7,6*h,12*h},{2.5f,2.5f*h,2},0xffdeb6,0,GLINT);
        }else{
            for(int j=-9;j<=9;j++)face(eye+V{2.f*j,-4.f+.068f*j*j,6},{3.7f,3.5f,3},dark,0,MATTE);
        }
    }
    face({0,49+5*mouth,106},{76+3*mouth,61+10*mouth,33},cream,1.85f);
    face({-21,32,117},{49,38,23},cream,1.1f);
    face({21,32,117},{49,38,23},cream,1.1f);
    if(mouth>.01f){
        // The jaw drops and the muzzle stretches. The tongue stays inside the lower lip.
        face({0,65+16*mouth,140},{21+15*mouth,4+28*mouth,9},0x502022,0,MOUTH);
        face({0,67+32*mouth,149},{11+11*mouth,10*mouth,2},0xff8483,0,MATTE);
    }
    for(int i=-15;i<=15;i++){
        float t=i/15.f;
        float y=65.f-10*t*t-mouth*6*(1-t*t);
        face({(29+10*mouth)*t,y,141.f-3*t*t},{2.1f,2.55f,2.7f},0x52231a,0,MATTE);
    }
    face({0,46-2*mouth,140},{1.9f,20,2.8f},0x57271b,0,MATTE);
    face({0,23,140},{25,16,13},0x49221f,.35f,NOSE);
    face({0,28,141},{19,15,10},0x46211d,.25f,NOSE);
    // The paw travels on an arc, around the muzzle instead of through it.
    // Construct the forearm between wrist and elbow for every pose.
    add({94,451-breath,14},{59,113,52},0xd98241,3.4f,turn(.38f));
    const float raised=g.listen+g.think;
    const float lift=g.lift;
    V paw={g.between(401,391,298)+lift*20,
           g.between(423-6*mouth,238-8*phase,345-breath)-lift*6,
           g.between(59,102,120)+lift*9};
    V elbow={g.between(357,370,402),g.between(493,431,452),34};
    V delta=paw-elbow;
    float angle=atan2f(delta.x,-delta.y);
    V arm=elbow+delta*.47f;
    add(arm,{57-7*g.listen,55+.36f*sqrtf(dot(delta,delta)),52},0xde8845,3.6f,turn(angle));
    M wrist=turn(g.between(-.18f,-.27f,.14f)+.16f*lift,0,.1f*raised);
    add(paw,{56+3*g.think-3*g.listen,55+11*g.listen,48},0xeda557,3.3f,wrist);
    auto finger=[&](V p,V r,float fur){
        add(paw+wrist.apply(p),r,0xefa45b,fur,wrist);};
    finger({-36,14,3},{21,26,29},2.2f);
    for(int j=-1;j<=1;j++)
        finger({23.f*j,-28-9*g.listen+7*j*j,20+10*g.listen},{14,21,15},2.3f);
}
// Supersample the home portrait directly from the same 3D scene.
bool portrait(const char *file){
    constexpr int size=146, samples=8;
    unsigned char pixels[size*size*4];
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        V sum{};
        int hits=0;
        for(int i=0;i<samples;i++)for(int j=0;j<samples;j++){
            float u=x+(i+.5f)/samples-size*.5f, v=y+(j+.5f)/samples-size*.5f;
            float d2=u*u+v*v;
            if(d2>square(72.f))continue;
            int px=int((240.f+u*3.17f)*scale), py=int((213.f+v*3.17f)*scale);
            sum=sum+(d2>square(65.f) ? rgb(0xfff8e7) : image[py*side+px]);
            hits++;
        }
        unsigned char *target=pixels+4*(y*size+x);
        V c=sum*(1.f/max(hits,1));
        auto channel=[](float n){return std::clamp(int(n+.5f),0,255);};
        target[0]=channel(c.x);
        target[1]=channel(c.y);
        target[2]=channel(c.z);
        target[3]=channel(255.f*hits/(samples*samples));
    }
    png_image pic{};
    pic.version=PNG_IMAGE_VERSION;
    pic.width=pic.height=size;
    pic.format=PNG_FORMAT_RGBA;
    return png_image_write_to_file(&pic,file,0,pixels,0,nullptr)!=0;
}

void save(const char *file){
    jpeg_compress_struct c{};
    jpeg_error_mgr err;
    c.err=jpeg_std_error(&err);
    jpeg_create_compress(&c);
    FILE *fp=fopen(file,"wb");
    if(!fp) std::abort();
    jpeg_stdio_dest(&c,fp);
    c.image_width=c.image_height=480;
    c.input_components=3;
    c.in_color_space=JCS_RGB;
    jpeg_set_defaults(&c);
    jpeg_set_quality(&c,79,TRUE);
    c.optimize_coding=TRUE;
    jpeg_start_compress(&c,TRUE);
    for(int y=0;y<480;y++){
        unsigned char row[1440];
        for(int x=0;x<480;x++){
            V color{};
            for(int dy=0;dy<scale;dy++)for(int dx=0;dx<scale;dx++)
                color=color+image[(scale*y+dy)*side+x*scale+dx];
            for(int channel=0;channel<3;channel++){
                float value=channel==0 ? color.x : channel==1 ? color.y : color.z;
                row[x*3+channel]=std::clamp(int(value/(scale*scale)+.5f),0,255);
            }
        }
        JSAMPROW ptr=row;
        jpeg_write_scanlines(&c,&ptr,1);
    }
    jpeg_finish_compress(&c);
    jpeg_destroy_compress(&c);
    if(fclose(fp)) std::abort();
}
}
int main(int argc,char **argv){
    if(argc!=3 && argc!=4)return 1;
    int frame=atoi(argv[1]);
    if(frame<0 || frame>=48)return 1;
    std::fill(depth.begin(),depth.end(),-900.f);
    const Gesture g=gesture(frame);
    cub(g);
    for(auto &b:bodies)solid(b);
    int i=0;
    for(auto &b:bodies)if(b.fur>0)plush(b,++i);
    voice_rays(g.mouth);
    save(argv[2]);
    if(argc==4 && !portrait(argv[3]))return 1;
}
