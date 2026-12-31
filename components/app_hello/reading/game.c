// SPDX-License-Identifier: Apache-2.0
#include "game.h"
#include "../../app_link/include/learning_link.h"
#include <stdio.h>
#include <stdlib.h>

enum { FIND, WHICH, THIS_IS, TRY, PRAISE, PERSIST=8, REST=11, LISTEN_AGAIN };
enum { SETTLE_MS=500, REWARD_MS=580, STROKE_MS=275, FRAME_MS=40 };

static const card_t *at(const lesson_t *g,unsigned pos)
{
    return &g->cards[(g->offset+pos)%g->count];
}

const card_t *lesson_card(const lesson_t *g) { return at(g,g->index); }

static void play(lesson_t *g,reading_cue_t cue)
{
    g->sound_error=!port_read_aloud(&cue);
    if (g->sound_error) fprintf(stderr,"Reading cue unavailable\n");
}

static void speak(lesson_t *g,phrase_t p) { play(g,(reading_cue_t){{p},1}); }

static void ask(lesson_t *g)
{
    play(g,(reading_cue_t){{g->cues[(g->rounds+g->index)%2],lesson_card(g)->sound},2});
}

static void learn(lesson_t *g,unsigned now)
{
    g->since=now;
    g->phase=LEARN;
    g->hint=false;
    g->seed=g->seed*1664525u+1013904223u;
    g->right=(g->seed>>31)!=0;
    unsigned target=(g->offset+g->index)%g->count;
    // Prefer a similar length. A child shouldn't be able to solve a phrase
    // question simply by counting the characters.
    unsigned skip=1+(g->seed>>8)%(g->count-1);
    if (g->rounds==1 && !g->index) skip=1;
    for (unsigned i=0;i<g->count-1;i++) {
        g->distractor=(target+skip)%g->count;
        if (g->cards[g->distractor].length==lesson_card(g)->length) break;
        skip=skip%(g->count-1)+1;
    }
    if (lesson_card(g)->review) { g->phase=CHOOSE; ask(g); }
    else speak(g,lesson_card(g)->sound);
}

static bool local_deck(lesson_t *g,unsigned next)
{
    // Switch packs only at a round boundary. Invalid optional data can never
    // strand a child outside the original nine-card course.
    bool more=!g->revision && (g->exploring != (next>=g->count));
    if (more) {
        size_t size=0;
        const uint8_t *deck=port_explore(&size);
        more=lesson_pack(g,deck,size) && g->count==12;
    }
    if (!more && !lesson_pack(g,g->starter,g->starter_size)) return false;
    g->exploring=more;
    return true;
}

bool lesson_start(lesson_t *g,unsigned now)
{
    // Leaving a missed question must not convert an assisted answer to a
    // first try or change the two choices under the child's finger.
    if (g->phase==CHOOSE && g->hint) {
        g->since=now;
        ask(g);
        return true;
    }
    if (!g->starter) {
        size_t size=0;
        const uint8_t *src=port_course(&size);
        if (!lesson_open(g,src,size)) { lesson_dispose(g); return false; }
        g->seed=now;
    }
    if (!g->remote) g->remote=malloc(DECK_BYTES);
    unsigned version=0;
    size_t n=g->remote ? learning_deck(g->remote,DECK_BYTES,&version) : 0;
    unsigned next=g->rounds ? g->offset+g->index+(g->phase>=REWARD) : 0;
    bool before=g->exploring;
    if (n && lesson_pack(g,g->remote,n)) g->exploring=false;
    else {
        version=0;
        if (!local_deck(g,next)) return false;
    }
    g->offset=(version!=g->revision || before!=g->exploring) ? 0 : next%g->count;
    g->revision=version;
    g->rounds++;
    g->index=0;
    learn(g,now);
    return true;
}

static void answer(lesson_t *g,bool right,unsigned now)
{
    const card_t *target=lesson_card(g);
    if (right!=g->right) {
        g->hint=true;
        play(g,(reading_cue_t){{g->cues[THIS_IS],g->cards[g->distractor].sound,g->cues[TRY],target->sound},4});
        return;
    }
    g->phase=REWARD;
    g->since=now;
    g->frame=0;
    if (!learning_result(target->word,g->hint,!target->review)) {
        g->unsaved=true;
        fprintf(stderr,"Reading result queue unavailable\n");
    }
    unsigned feedback=g->hint ? PERSIST+(g->retry++%3) : PRAISE+(g->praise++%4);
    play(g,(reading_cue_t){{g->cues[feedback],target->sound},2});
}

bool lesson_step(lesson_t *g,unsigned now)
{
    if (g->phase!=REWARD && g->phase!=WRITE) return false;
    unsigned age=now-g->since;
    if (age<REWARD_MS) return false;
    unsigned frame=(age-REWARD_MS)/FRAME_MS;
    if (g->phase==WRITE && frame==g->frame) return false;
    g->frame=frame;
    g->phase=age-REWARD_MS>=lesson_card(g)->strokes*STROKE_MS+550 ? READY : WRITE;
    return true;
}

unsigned lesson_progress(const lesson_t *g)
{
    return g->phase==WRITE ? g->frame*FRAME_MS*256/STROKE_MS : 0xffff;
}

bool lesson_rows(const lesson_t *g)
{
    return lesson_card(g)->length>2 || g->cards[g->distractor].length>2;
}

static bool choose(lesson_t *g,int x,int y,unsigned now)
{
    bool rows=lesson_rows(g);
    if (now-g->since<SETTLE_MS) return false;
    if (x<14 || x>=466 || y>=464) return false;
    if (rows ? (y<220 || (y>=335 && y<349)) : (y<278 || (x>=233 && x<247))) return false;
    bool second=rows ? y>=349 : x>=247;
    if (g->hint && second!=g->right) return false;
    answer(g,second,now);
    return true;
}

bool lesson_tap(lesson_t *g,int x,int y,unsigned now)
{
    bool replay=x>=375 && y<=104;
    bool next=x>=356 && y>=350;
    if (g->phase==COLLECT) {
        if (next) return lesson_start(g,now);
        if (replay) speak(g,g->cues[REST]);
        else if (y>=140 && y<325) speak(g,at(g,(unsigned)x/160)->sound);
        else return false;
        return true;
    }
    if (g->phase==CHOOSE) {
        if (replay || (y>=85 && y<(lesson_rows(g) ? 205 : 264))) ask(g);
        else return choose(g,x,y,now);
        return true;
    }
    if (g->phase==REWARD || g->phase==WRITE) {
        if (!replay) return false;
        speak(g,lesson_card(g)->sound);
        return true;
    }
    if (next && g->phase==LEARN) {
        g->phase=CHOOSE;
        g->since=now;
        ask(g);
    } else if (next && g->index==ROUND_SIZE-1) {
        g->phase=COLLECT;
        speak(g,g->cues[REST]);
    } else if (next) {
        g->index++;
        learn(g,now);
    } else if (replay || (x>=80 && x<396 && y>=80)) {
        if (!replay && g->phase==READY) {
            g->phase=WRITE;
            g->since=now-REWARD_MS;
            g->frame=0;
        }
        speak(g,lesson_card(g)->sound);
    } else return false;
    return true;
}

void lesson_dispose(lesson_t *g)
{
    free(g->remote);
    *g=(lesson_t){0};
}
