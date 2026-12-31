// SPDX-License-Identifier: Apache-2.0
#include "physics.h"
#include "levels.h"
#include <math.h>

static const float dt=.001f*LAB_STEP_MS;

static float bound(float x,float lo,float hi)
{
    return x<lo ? lo : x>hi ? hi : x;
}

// A continuously tangent ball-center locus. The renderer offsets this curve
// along the normal by one radius to draw the visible face of the track.
float lab_track_y(float x)
{
    if (x<LAB_START) {
        float d=bound(x-LAB_START,-46,0);
        return 155+2.181289f*d*(1+d/92);
    }
    if (x<LAB_LOW) {
        float d=LAB_LOW-x;
        return 282-d*(132.f/82+d*((127.f/67-132.f/82)/67));
    }
    if (x<=385) {
        float d=x-LAB_PIVOT;
        return 348-d*d*(d<0 ? 66.f/(82*82) : 98.f/(145*145));
    }
    float d=bound(x-385,0,60);
    return 250-(196.f/145)*d*(1-d/120);
}

static float ramp(float x,float a,float b,float from,float to)
{
    float u=bound((x-a)/(b-a),0,1);
    return from+(to-from)*u*u*(3-2*u);
}

float lab_path_y(const lab_t *s,float x)
{
    if (s->level<=1) return lab_track_y(x);
    // The second hill is steeper. Its position varies slightly between visits.
    float ridge=275+(int)(s->variant%3)*5;
    float crest=s->level==2 ? 201 : 169;
    if (x<193) return ramp(x,65,193,117,278);
    if (x<ridge) return ramp(x,193,ridge,278,crest);
    if (x<365) return ramp(x,ridge,365,crest,264);
    return ramp(x,365,453,264,212);
}

void lab_set_ball(lab_t *s,int x)
{
    s->x=bound(x,LAB_START,LAB_PIVOT);
    s->y=lab_path_y(s,s->x);
    s->high=s->x<125;
    s->vx=s->peak_x=s->peak_y=0;
    s->active=s->rang=false;
    s->stars=0;
    s->elapsed_ms=0;
}

static lab_cue_t roll(lab_t *s)
{
    // Integrate speed along the tangent, including the rotational inertia
    // of a solid sphere (5/7 g). Extra rolling resistance damps the return.
    float slope=(lab_path_y(s,s->x+1)-lab_path_y(s,s->x-1))*.5f;
    float tx=1/sqrtf(1+slope*slope);
    float drag=s->peak_x && (!s->tilt || s->rang) ? 3.6f : .34f;
    float push=s->rang ? 0 : s->tilt*25.f;
    float dv=((1000*slope+push)*tx-drag*s->vx)*dt;
    s->x+=(s->vx+dv*.5f)*tx*dt;
    s->vx+=dv;
    if (s->x<LAB_START || (!s->rang && s->x>=374)) {
        s->x=s->x<LAB_START ? LAB_START : 374;
        s->vx*=-.35f;
    }
    s->y=lab_path_y(s,s->x);
    for (int i=0;i<s->star_count;i++) if (s->x>=s->star_x[i]) s->stars|=1u<<i;
    float valley=s->level<=1 ? LAB_PIVOT : 193;
    if (!s->rang && (s->x>=374 || (!s->peak_x && s->x>valley && s->vx<=0))) {
        s->peak_x=s->x;
        s->peak_y=s->y;
        s->rang=s->x>=374;
        s->solved=s->rang && s->stars==(1u<<s->star_count)-1;
        return s->rang ? LAB_DING : LAB_HIGHER;
    }
    if (s->level>1 && s->x>275+(int)(s->variant%3)*5) valley=365;
    if (s->peak_x && fabsf(s->x-valley)<1 && fabsf(s->vx)<5) {
        s->x=valley;
        s->y=lab_path_y(s,s->x);
        s->vx=0;
        s->active=false;
    }
    return LAB_CUE_COUNT;
}

enum { WATER_LINE=261, BOTTOM=445, SPLASH_MS=520, STONE=1 };

int lab_item_x(const lab_t *s,int item)
{
    return s->tray[0]==item ? 80 : s->tray[1]==item ? 240 : 400;
}

int lab_waterline(const lab_t *s,int x)
{
    return WATER_LINE-(x-240)*s->tilt/690;
}

static const int half[]={36,29,40};

static float load(const lab_t *s,int item)
{
    static const float density[]={.5f,2.6f,.375f};
    return density[item]+s->cargo[item]*.43f;
}

void lab_drop(lab_t *s,int item,int y)
{
    // A drag to the bottom is still a drop through the surface. Make the
    // entry visible even when a child covers the destination with a hand.
    if (item!=STONE && s->level>1 && s->water_y[item]>0)
        s->cargo[item]=(s->cargo[item]+1)%s->level;
    if (!s->cargo[item]) s->water_y[item]=bound(y,145,WATER_LINE-66);
    s->water_v[item]=0;
    s->water_pending=item+1;
    s->splash[item]=0;
    s->active=true;
}

static bool immerse(lab_t *s,int i)
{
    int surface=lab_waterline(s,lab_item_x(s,i));
    float density=load(s,i);
    float y=s->water_y[i], v=s->water_v[i];
    float rest=density>=1 ? BOTTOM-half[i] : surface+half[i]*(2*density-1);
    if (!y || (y==rest && !v)) return false;
    // Buoyancy is proportional to displaced volume. A simple prismatic
    // approximation gives a different equilibrium draft for each floater.
    float entry=surface-half[i];
    float wet=bound((y-entry)/(2*half[i]),0,1);
    float drag=wet*(density>=1 ? 3.8f : 8.5f/density);
    v=(v+dt*1300*(1-wet/density))/(1+dt*drag);
    float next=y+v*dt;
    bool splash=y<entry && next>=entry;
    bool landed=false;
    if (splash) s->splash[i]=SPLASH_MS;
    if (next>=BOTTOM-half[i] || (fabsf(next-rest)<.4f && fabsf(v)<1)) {
        landed=true;
        next=rest;
        v=0;
    }
    s->water_y[i]=next;
    s->water_v[i]=v;
    s->active=true;
    return s->cargo[i] ? landed : splash;
}

static lab_cue_t water(lab_t *s)
{
    lab_cue_t cue=LAB_CUE_COUNT;
    s->active=false;
    for (int i=0;i<3;i++) {
        if (s->splash[i]) {
            s->splash[i]-=LAB_STEP_MS;
            s->active=true;
        }
        if (immerse(s,i) && s->water_pending==i+1) {
            cue=load(s,i)>=1 ? LAB_SINK : LAB_FLOAT;
            s->water_pending=0;
        }
    }
    if (!s->active && s->attempts) {
        if (s->level==1) s->solved|=s->water_y[STONE] && (s->water_y[0] || s->water_y[2]);
        else s->solved|=s->cargo[s->target_item]==s->level-1;
    }
    return cue;
}

static lab_cue_t tilt(lab_t *s)
{
    // Equal blocks weigh the same. Their moments about the pivot, not the
    // count alone, determine the angle against a weak centering spring.
    int moment=s->blocks[1]*s->arm[1]-s->blocks[0]*s->arm[0];
    float target=bound(moment*(7.f/128),-10,10);
    s->speed+=dt*(72*(target-s->angle)-15*s->speed);
    s->angle+=s->speed*dt;
    if (fabsf(s->angle-target)>.03f || fabsf(s->speed)>.3f) return LAB_CUE_COUNT;
    s->angle=target;
    s->speed=0;
    s->active=false;
    s->solved=!moment && s->blocks[0]>0;
    return s->solved ? LAB_LEVEL : LAB_TILT;
}

void lab_project(lab_t *s,int x)
{
    // Similar triangles. Effective source at x=24 inside the flashlight.
    // A hand puppet of height 114 casts a 145..310 px image on the wall.
    s->rabbit_x=x<155 ? 155 : x>304 ? 304 : x;
    int distance=s->rabbit_x-24;
    s->shadow_height=(40610+distance/2)/distance;
}

lab_cue_t lab_step(lab_t *s)
{
    s->elapsed_ms+=LAB_STEP_MS;
    if (s->page==LAB_BALL) return roll(s);
    if (s->page==LAB_WATER) return water(s);
    if (s->page==LAB_BALANCE) return tilt(s);
    if (s->page==LAB_SHADOW && !s->held && s->tilt) {
        s->move_fraction+=s->tilt*2;
        int x=s->rabbit_x+s->move_fraction/100;
        s->move_fraction%=100;
        lab_project(s,x);
        lab_match(s);
        if (x>=155 && x<=304) return LAB_CUE_COUNT;
    }
    s->active=false;
    return LAB_CUE_COUNT;
}
