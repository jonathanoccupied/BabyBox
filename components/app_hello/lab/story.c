// SPDX-License-Identifier: Apache-2.0
#include "story.h"
#include "audio.h"

// One bit per choice, earliest first. The route only lives in this session.
// The 13 prompts match tools/lab/story_lines.py, independent of playback state.
unsigned story_prompt(const story_t *s)
{
    switch (s->stage) {
    case 0: return 0;
    case 1: return 1+(s->path&1);
    case 2: return 3+((s->path>>1)&1);
    case 3: return 5+2*((s->path>>1)&1)+((s->path>>2)&1);
    default: return 9+(s->path&1)+2*((s->path>>3)&1);
    }
}

static void narrate(story_t *s)
{
    s->failed=!lab_say_story(story_prompt(s));
    if (s->failed) port_stop_narration();
}

void story_begin(story_t *s,unsigned now)
{
    *s=(story_t){.active=true,.changed=now};
    narrate(s);
}

bool story_tick(story_t *s,unsigned now)
{
    // Animate the illustration at 10 Hz without advancing the child's turn.
    unsigned frame=(now-s->changed)/100;
    if (!s->active || frame==s->frame) return false;
    s->frame=frame;
    return true;
}

bool story_choose(story_t *s,story_hit_t hit,unsigned now)
{
    if (!s->active) return false;
    if (hit==STORY_SPEAK) {
        narrate(s);
        return true;
    }
    unsigned stage=s->stage, path=s->path;
    if (hit==STORY_PREVIOUS && stage) {
        --stage;
        path&=(1u<<stage)-1;
    } else if (hit==STORY_LEFT || hit==STORY_RIGHT) {
        if (stage<4) {
            if (hit==STORY_RIGHT) path|=1u<<stage;
            ++stage;
        } else if (hit==STORY_LEFT) path^=8;
        else stage=path=0;
    } else return false;
    *s=(story_t){.active=true,.stage=stage,.path=path,.changed=now};
    narrate(s);
    return true;
}

story_hit_t story_hit(const story_t *s,int x,int y)
{
    if (x<0 || x>=480 || y<0 || y>=480) return STORY_NONE;
    if (y<94 && y>8) {
        if (x>=16 && x<=88) return STORY_HOME;
        if (s->stage && x>=94 && x<=159) return STORY_PREVIOUS;
        if (x>=390 && x<=466) return STORY_SPEAK;
    }
    if (y>=334 && y<=460) {
        if (x>=24 && x<=229) return STORY_LEFT;
        if (x>=251 && x<=456) return STORY_RIGHT;
    }
    return STORY_NONE;
}
