// SPDX-License-Identifier: Apache-2.0
#include "music_resume.h"
#include <string.h>

static unsigned find(const music_history_t *h,unsigned clip,int track)
{
    for (unsigned i=0;i<h->count;i++) {
        if (h->marks[i].clip==clip && (clip || h->marks[i].track==track)) return i;
    }
    return h->count;
}

unsigned music_saved_ms(const music_history_t *h,unsigned clip,const app_link_audio_t *info)
{
    unsigned i=find(h,clip,0);
    if (i==h->count || !info->asset[0] || strcmp(h->marks[i].asset,info->asset)) return 0;
    return info->ms && h->marks[i].ms>=info->ms ? 0 : h->marks[i].ms;
}

static void forget(music_history_t *h,unsigned clip,int track)
{
    unsigned i=find(h,clip,track);
    if (i<h->count) {
        memmove(h->marks+i,h->marks+i+1,(h->count-i-1)*sizeof(song_mark_t));
        --h->count;
    }
    if (h->focus==clip) h->focus=0;
}

static void remember(music_history_t *h,toy_t old)
{
    // Read while the speaker still owns this selection. If a new stream was
    // interrupted during opening, keep its previous confirmed position.
    song_mark_t mark=h->current;
    mark.ms=port_position(old.token);
    if (mark.ms<old.start_ms) mark.ms=old.start_ms;
    // The last samples may have reached the speaker before FINISHED arrives.
    if (h->duration_ms && mark.ms>=h->duration_ms) {
        forget(h,mark.clip,mark.track);
        return;
    }
    if (!mark.ms || (mark.clip && !mark.asset[0])) return;
    forget(h,mark.clip,mark.track);
    if (h->count<MUSIC_HISTORY) ++h->count;
    memmove(h->marks+1,h->marks,(h->count-1)*sizeof(song_mark_t));
    h->marks[0]=mark;
    h->focus=mark.clip;
}

static unsigned select_song(music_history_t *h,toy_t next,bool resume)
{
    song_mark_t mark={.clip=next.clip,.track=next.track};
    unsigned start=0;
    if (next.clip) {
        app_link_audio_t info={0};
        // Rendering uses a try-lock. Resolve a contended version once on tap.
        (void)port_audio(next.clip,&info);
        if (!info.asset[0]) port_music_asset(next.clip,info.asset);
        memcpy(mark.asset,info.asset,sizeof mark.asset);
        h->duration_ms=info.ms;
        if (resume) start=music_saved_ms(h,next.clip,&info);
    } else {
        h->duration_ms=port_local_song_ms(next.track);
        unsigned i=find(h,0,next.track);
        if (resume && i<h->count && h->marks[i].ms<h->duration_ms) start=h->marks[i].ms;
    }
    h->current=mark;
    h->focus=0;
    if (!start && (!next.clip || mark.asset[0])) forget(h,next.clip,next.track);
    return start;
}

toy_t music_transition(music_history_t *h,toy_t old,action_t action,toy_t next)
{
    if (old.screen==SONG && !old.prompt && !old.ended) {
        if (action==FINISHED || action==REPEAT) forget(h,old.clip,old.track);
        else if (old.token!=next.token) remember(h,old);
    }
    if (next.screen==SONG && next.fx==PLAY) {
        // A direct card selection or its spoken introduction resumes. Natural
        // advancement, explicit replay and next/previous start at the beginning.
        bool resume=action==MUSIC || (action==FINISHED && old.screen==SONG && old.prompt);
        next.start_ms=select_song(h,next,resume);
    }
    return next;
}
