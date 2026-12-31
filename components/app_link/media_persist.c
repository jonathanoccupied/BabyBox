// SPDX-License-Identifier: Apache-2.0
#include "media_persist.h"
#include "media_store.h"
#include "link_internal.h"
#include <stdint.h>
#include <string.h>

// One validator, owned by the sync task. Never allocate a complete movie in RAM.
static struct {
    unsigned header;
    uint32_t length;
    size_t pcm, jpeg, seen;
} packet;

static bool consume(const void *data,size_t size)
{
    const uint8_t *p=data;
    size_t left=size;
    while (left) {
        if (packet.header<4) {
            packet.length|=(uint32_t)*p++<<(packet.header++*8);
            left--;
            if (packet.header==4) {
                packet.pcm=(packet.length>>31) ? 1600 : 3200;
                packet.jpeg=packet.length&0x7fffffff;
                if (packet.jpeg<4 || packet.jpeg>196608) return false;
            }
            continue;
        }
        if (packet.pcm) {
            size_t skip=left<packet.pcm ? left : packet.pcm;
            packet.pcm-=skip;
            left-=skip;
            p+=skip;
            continue;
        }
        size_t n=packet.seen,remaining=packet.jpeg-n;
        if ((n==0 || remaining==2) && *p!=0xff) return false;
        if ((n==1 && *p!=0xd8) || (remaining==1 && *p!=0xd9)) return false;
        size_t skip=(n>=2 && remaining>2) ? remaining-2 : 1;
        if (skip>left) skip=left;
        packet.seen+=skip;
        p+=skip;
        left-=skip;
        if (packet.seen==packet.jpeg) memset(&packet,0,sizeof packet);
    }
    return media_store_write(data,size);
}

bool media_persist(const char *path,const char *asset,size_t size)
{
    if (!media_store_begin(asset,size)) return false;
    memset(&packet,0,sizeof packet);
    bool valid=link_fetch(path,size,consume) && !packet.header;
    return media_store_finish(valid) && valid;
}
