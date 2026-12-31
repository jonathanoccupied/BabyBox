// SPDX-License-Identifier: Apache-2.0
// Offline rig controls. Both directions use the same 3D trajectory and lighting.
#pragma once

struct Gesture {
    float listen=0, think=0, phase=0, mouth=0, blink=0, lift=0;

    float between(float speaking, float hearing, float thinking) const {
        return speaking+(hearing-speaking)*listen+(thinking-speaking)*think;
    }
    V palette(int orange,int mint,int lilac) const {
        return rgb(orange)*(1-listen-think)+rgb(mint)*listen+rgb(lilac)*think;
    }
};

Gesture gesture(int frame) {
    Gesture g;
    if(frame<6)g.mouth=frame*.2f;
    if(frame==6||frame==16)g.blink=.54f;
    if(frame==7||frame==17)g.blink=1;
    if(frame>=8&&frame<18) {
        g.listen=1;
        if(frame<16)g.phase=(frame-8)/7.f;
    } else if(frame>=18 && frame<24) {
        g.think=1;
        g.phase=(frame-18)/5.f;
    } else if(frame>=24) {
        const float t=((frame-24)%8+1)/9.f;
        const float ease=t*t*(3-2*t);
        if(frame<32)g.listen=ease;
        else if(frame<40) { g.listen=1-ease; g.think=ease; }
        else g.think=1-ease;
        g.lift=sinf(pi*t);
    }
    return g;
}

// Rounded sound rays on either side of the face. Each has an inner highlight,
// amber rim and a soft contact shadow. The closed mouth emits no rays.
void voice_rays(float level) {
    if(level<=0)return;
    for(int y=scale*212;y<scale*342;y++)for(int x=0;x<side;x++){
        float dx=fabsf(x/float(scale)-240);
        if(dx<132)continue;
        float dy=y/float(scale)-277+level*5;
        V &c=image[y*side+x];
        for(int i=0;i<3;i++){
            float a=sat((level-.19f*i)*4);
            if(a<=0)continue;
            float r=40.f+23*i+level*7;
            float t=std::clamp(atan2f(dy,dx-126),-.54f*a,.54f*a);
            float u=dx-126-r*cosf(t),v=dy-r*sinf(t);
            float dist=sqrtf(u*u+v*v),rad=3.1f+2.5f*level;
            c=mix(c,rgb(0xb54b21),a*.32f*sat((rad+5-sqrtf(u*u+square(v-3)))*.4f));
            c=mix(c,rgb(0xed8123),a*sat(rad+3.5f-dist));
            c=mix(c,rgb(0xfffee7),a*sat(rad+.6f-dist));
        }
    }
}
