// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stdbool.h>

// Legacy Studio has no audio artwork. The background worker and native
// simulator share this deterministic RGB565 fallback, never the UI task.
enum { ART_SIDE=224 };
static inline void app_audio_art(uint16_t *out,unsigned clip,bool voice)
{
    static const uint16_t colors[]={0x453a,0xead0,0x8a7b,0x342e,0xe34a,0x447d,0xcc46,0x6a5b};
    uint16_t base=colors[clip%8];
    uint16_t light=(uint16_t)(((base&0xf7de)>>1)+0x7bef);
    uint16_t ink=(base&0xe79c)>>2;
    for (int y=-112;y<112;y++) {
        for (int x=-112;x<112;x++) {
            int r=x*x+y*y;
            uint16_t color=(x+y < -103 || x+y > 137) ? light : base;
            if (voice) {
                if (r<82*82) color=light;
                int i=(x+72)/16;
                int amp=12+(int)((clip*19u+i*i*11u+7u*i)%36u);
                int dy=y>amp ? y-amp : y< -amp ? y+amp : 0;
                int dx=x+64-16*i;
                if (i>=0 && i<=8 && dx*dx+dy*dy<=30) color=ink;
            } else {
                if (r<86*86) color=ink;
                if ((r>72*72 && r<74*74) || (r>60*60 && r<62*62)) color=base;
                if (r<44*44) color=light;
                if ((x+8)*(x+8)+(y-15)*(y-15)<12*12 ||
                    (x>=-4 && x<4 && y>=-24 && y<=15) ||
                    (x>=0 && x<21 && y>=-24+x/2 && y< -12+x/2)) color=ink;
            }
            *out++=color;
        }
    }
}
