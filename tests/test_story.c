// SPDX-License-Identifier: Apache-2.0
#include "lab/story.h"
#include <limits.h>
#include <assert.h>
#include <stdio.h>
static unsigned heard,plays,stops;
void port_stop_narration(void) { ++stops; }
static bool available=true;
bool lab_say_story(unsigned index)
{
    assert(index<13);
    heard=index;
    ++plays;
    return available;
}

static void all_routes(void)
{
    unsigned coverage=0;
    for (unsigned route=0;route<16;++route) {
        story_t s={0};
        const unsigned cues[]={0,1+(route&1),3+((route>>1)&1),
                               5+2*((route>>1)&1)+((route>>2)&1),
                               9+(route&1)+2*(route>>3)};
        story_begin(&s,24);
        for (unsigned i=0;i<5;i++) {
            assert(s.active && !s.failed && s.stage==i && s.path==(route&((1u<<i)-1)));
            assert(heard==cues[i] && s.frame==0);
            coverage|=1u<<heard;
            unsigned count=plays;
            assert(story_choose(&s,STORY_SPEAK,130) && plays==count+1 && heard==cues[i]);
            if (i<4) assert(story_choose(&s,(route>>i)&1 ? STORY_RIGHT:STORY_LEFT,300+i*200));
        }
        assert(story_choose(&s,STORY_LEFT,1800));
        assert(s.stage==4 && s.path==(route^8) && heard==9+(route&1)+2*!(route&8));
        assert(story_choose(&s,STORY_PREVIOUS,2100) && s.stage==3 && s.path==(route&7));
        assert(heard==cues[3]);
        assert(story_choose(&s,STORY_LEFT,2300) && heard==9+(route&1));
        assert(story_choose(&s,STORY_RIGHT,2500) && s.stage==0 && s.path==0 && heard==0);
        assert(!story_choose(&s,STORY_PREVIOUS,2600) && !s.stage);
    }
    assert(coverage==8191);
}

int main(void)
{
    all_routes();
    story_t s={0};
    assert(!story_choose(&s,STORY_LEFT,10));
    story_begin(&s,UINT_MAX-50);
    assert(!story_tick(&s,12));
    assert(story_tick(&s,50) && s.frame==1);
    assert(story_hit(&s,128,390)==STORY_LEFT && story_hit(&s,360,390)==STORY_RIGHT);
    assert(story_hit(&s,240,399)==STORY_NONE && story_hit(&s,25,462)==STORY_NONE);
    assert(story_hit(&s,50,48)==STORY_HOME && story_hit(&s,429,49)==STORY_SPEAK);
    assert(story_hit(&s,128,49)==STORY_NONE);
    assert(!story_choose(&s,STORY_NONE,1234));
    available=false;
    assert(story_choose(&s,STORY_RIGHT,1300) && s.failed && heard==2);
    assert(story_hit(&s,127,49)==STORY_PREVIOUS);
    assert(story_choose(&s,STORY_RIGHT,1600) && s.failed && heard==4);
    assert(story_choose(&s,STORY_PREVIOUS,1800) && heard==2);
    assert(stops==3);
    available=true;
    assert(story_choose(&s,STORY_LEFT,1900) && !s.failed && heard==3);
    assert(story_choose(&s,STORY_PREVIOUS,2300) && story_choose(&s,STORY_PREVIOUS,2600));
    assert(s.path==0 && s.stage==0 && !s.failed);
    puts("Story · 16 paths / 4 endings / 13 prompts, previous, replay and fallback PASS");
}
