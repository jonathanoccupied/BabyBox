// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <math.h>
#include <stdbool.h>

typedef struct {
    float zero,gravity;
    unsigned count;
    int lean;
} roll_t;

// Estimate the horizontal gravity component. Integrate short turns on the
// gyro, then correct towards gravity, so a held angle works without drift.
static inline int roll_update(roll_t *r,float ax,float gy,unsigned ms)
{
    if (!isfinite(ax) || !isfinite(gy) || fabsf(ax)>1.3f || fabsf(gy)>500 ||
        ms>150 || !ms) {
        *r=(roll_t){0};
        return 0;
    }
    if (r->count<10) {
        ++r->count;
        r->zero+=(ax-r->zero)/r->count;
        r->gravity=r->zero;
        return 0;
    }
    float w=80.f/(80.f+ms);
    float prediction=r->gravity-gy*ms*.0000174533f;
    r->gravity=prediction*w+ax*(1-w);
    int lean=(int)((r->zero-r->gravity)*300);
    if (lean>100) lean=100;
    if (lean< -100) lean=-100;
    r->lean=lean>=-12 && lean<=12 ? 0 : lean;
    return r->lean;
}

// Angular velocity about the screen normal, in degrees per second.
// A gentle clockwise twist gives positive input.
static inline int motion_turn(float gz)
{
    if (!isfinite(gz) || fabsf(gz)>500 || fabsf(gz)<8) return 0;
    if (gz>=75) return -100;
    if (gz<=-75) return 100;
    return (int)(-gz*100/75);
}

typedef struct { unsigned quiet,wait; bool armed; } pulse_t;

// Use total acceleration so simply tilting the board cannot fire a pulse.
// Require a return to rest before rearming, even after the cooldown.
static inline bool motion_pulse(pulse_t *p,float x,float y,float z,unsigned ms)
{
    float g=sqrtf(x*x+y*y+z*z);
    if (!ms || ms>150 || !isfinite(g) || g<.45f || g>1.6f) {
        *p=(pulse_t){0};
        return false;
    }
    p->wait=p->wait>ms ? p->wait-ms : 0;
    float delta=fabsf(g-1);
    if (delta<.10f && !p->armed) {
        p->quiet+=ms;
        if (p->quiet>=120) p->armed=true;
    } else if (delta>=.10f) p->quiet=0;
    if (delta<.22f || !p->armed) return false;
    if (p->wait) { p->armed=false; return false; }
    *p=(pulse_t){.wait=450};
    return true;
}

typedef struct { float x,y; } heading_t;

// Relative field direction, only while playing a gear puzzle. The signed
// cross product is continuous at north. Reject saturation, weak projections
// and large reversals. This is a small-angle input, not a compass display.
static inline int motion_heading(heading_t *h,float x,float y)
{
    float length=sqrtf(x*x+y*y);
    if (!isfinite(length) || length<3 || length>200) return 0;
    x/=length;
    y/=length;
    if (h->x==0 && h->y==0) *h=(heading_t){x,y};
    float sine=h->x*y-h->y*x;
    if (x*h->x+y*h->y<0 || fabsf(sine)<.10f) return 0;
    if (sine>.55f) return 100;
    if (sine<-.55f) return -100;
    return (int)(sine*180);
}
