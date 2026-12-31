#include "library.h"
#include <string.h>
#include <zlib.h>
#include "reading/game.h"
enum { MAGIC=0x31424444, MAX_ENTRIES=64, HEAD=8, ENTRY=32, NAME=16 };

static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

bool library_read_atlas(const library_t *lib,uint8_t *out,size_t size)
{
    clip_t clip=library_get(lib,9,0,"pictures");
    uLongf actual=size;
    return out && size && clip.data && uncompress(out,&actual,clip.data,clip.length)==Z_OK &&
           size==actual;
}

size_t library_course_size(clip_t clip)
{
    if (!clip.data || clip.length<16 || clip.length>DECK_BYTES) return 0;
    if (!memcmp(clip.data,"REZ1",4)) {
        uint32_t n=u32(clip.data+4);
        return n>=16 && n<=DECK_BYTES ? n : 0;
    }
    return !memcmp(clip.data,"RE01",4) && !memcmp(clip.data+8,"HZ01",4) ? clip.length : 0;
}

bool library_read_course(clip_t clip,uint8_t *out,size_t size)
{
    if (!out || !size || library_course_size(clip)!=size) return false;
    if (!memcmp(clip.data,"RE01",4)) memcpy(out,clip.data,size);
    else {
        uLongf bytes=size;
        if (uncompress(out,&bytes,clip.data+8,clip.length-8)!=Z_OK || bytes!=size) return false;
    }
    return !memcmp(out,"RE01",4) && !memcmp(out+8,"HZ01",4);
}

bool library_open(library_t *out, const void *data, size_t size)
{
    const uint8_t *p=data;
    if (!out || !p || size<HEAD || u32(p)!=MAGIC) return false;
    unsigned count=u32(p+4);
    if (!count || count>MAX_ENTRIES || HEAD+count*ENTRY>size) return false;
    size_t limit=HEAD+count*ENTRY;
    for (unsigned i=0;i<count;i++) {
        const uint8_t *item=p+HEAD+i*ENTRY;
        unsigned kind=u32(item);
        size_t start=u32(item+4), len=u32(item+8);
        if (kind<1 || kind>11 || start%4 || start<limit || start>size ||
            !len || len>size-start || (kind!=1 && kind<6 && len%2) ||
            !memchr(item+NAME,0,ENTRY-NAME)) return false;
        if (kind==11 && strcmp((const char *)item+NAME,"story")) return false;
        if (kind==10 && strcmp((const char *)item+NAME,"explore")) return false;
        if (kind==9 && strcmp((const char *)item+NAME,"pictures")) return false;
        if (kind==8 && strcmp((const char *)item+NAME,"hints")) return false;
        if (kind==7 && (strcmp((const char *)item+NAME,"lab") || len<4 ||
                       (memcmp(p+start,"LA01",4) && memcmp(p+start,"LA02",4)))) return false;
        if (kind==6 && (strcmp((const char *)item+NAME,"reading") ||
                       !library_course_size((clip_t){p+start,len}))) return false;
        if (kind==5 && (strcmp((const char *)item+NAME,"zh24") || len<8 ||
                       memcmp(p+start,"BX24",4))) return false;
        limit=start+len;
    }
    *out=(library_t){p,count};
    return true;
}

int library_count(const library_t *lib, unsigned kind)
{
    int total=0;
    for (unsigned i=0;i<lib->count;i++) {
        if (u32(lib->base+HEAD+i*ENTRY)==kind) ++total;
    }
    return total;
}

clip_t library_get(const library_t *lib, unsigned kind, int index, const char *name)
{
    if (index<0) return (clip_t){0};
    for (unsigned i=0;i<lib->count;i++) {
        const uint8_t *item=lib->base+HEAD+i*ENTRY;
        if (u32(item)!=kind || (name && strcmp(name,(const char *)item+NAME))) continue;
        if (!index--) return (clip_t){lib->base+u32(item+4),u32(item+8)};
    }
    return (clip_t){0};
}
