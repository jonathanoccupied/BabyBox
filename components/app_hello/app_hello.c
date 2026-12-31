// SPDX-License-Identifier: Apache-2.0
// Modified by BabyBox contributors for the BabyBox application.
#include "controller.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GSP_BUNDLE_ENABLE_RAW_IDS 1
#include "bundle_gsp.h"

enum {
    EDGE_PX=32, PAGE_MS=240, SWAP_MS=220, COAST_MS=180, RETURN_MS=160, CONTROLS_MS=1550,
    TAP_SLOP=18, SWIPE_PX=60, TAP_MS=115, POSTER_COLOR=0x955f,
    WAKE_HOLD_MS=450, POSE_MS=40, RETRY_MS=TICK_MS, POSE_GRACE_MS=100,
    VOICE_MID=25, VOICE_STRONG=55, VOICE_PEAK=80,
    COMMAND_MS=19500, PROCESSING_MS=36000, // capture + bounded network turn + delivery
    FIRST_TRANSITION=24, BETWEEN=8, LEG=BETWEEN+1, LOOP=3*LEG
};

static const uint16_t layers[] = {
    GSP_TOY_BIND_HOME, GSP_TOY_BIND_MOVIE, GSP_TOY_BIND_SONG, GSP_TOY_BIND_NOTES,
    GSP_TOY_BIND_RECORD, GSP_TOY_BIND_QUESTION,
};
static int (*const set_x[])(esp_gsp_handle_t,int32_t)={
    gsp_toy_home_set_x, gsp_toy_movie_set_x, gsp_toy_song_set_x, gsp_toy_notes_set_x,
    gsp_toy_record_set_x, gsp_toy_question_set_x,
};

static void show(struct app_hello *c, uint16_t bind, bool visible)
{
    const uint32_t mask=UINT32_C(1)<<bind;
    if (!!(c->visible & mask)==visible) return;
    esp_gsp_err_t err=esp_gsp_set_visible(c->ui,bind,visible);
    if (err==ESP_GSP_OK) c->visible^=mask;
    else fprintf(stderr,"Visibility %u failed (%d)\n",bind,err);
}

// Gallery and playback share one full-screen canvas and its two frame slots.
static screen_t layer(toy_t s)
{
    screen_t page=toy_page(s);
    return (page==GALLERY || page==LESSON || page==LABORATORY) ? MOVIE : page;
}

void controller_paint(struct app_hello *c, unsigned now)
{
    const toy_t s=c->settings.visible ? (toy_t){.screen=LABORATORY} : c->state;
    const screen_t page=toy_page(s);
    for (unsigned i=0;i<sizeof layers/sizeof *layers;i++)
        show(c,layers[i],layer(s)==i || (c->page.active && c->page.from==i) || (i==HOUSE && c->page.drag));
    const bool still=!c->page.active;
    const bool loading=page==MOVIE && (!c->film.ready || c->film.waiting);
    const bool fullscreen=page==MOVIE && (!s.paused || s.photo) && !s.prompt && !loading && !c->controls;
    bool player=still && page>=MOVIE && page<=MESSAGES && !fullscreen && !s.photo;
    show(c,GSP_TOY_BIND_POSTER,page==MOVIE && !c->film.ready);
    show(c,GSP_TOY_BIND_HOUSE,still && page!=HOUSE && page!=ASK && page!=GALLERY && page!=LESSON && page!=LABORATORY && !fullscreen);
    show(c,GSP_TOY_BIND_PLAY,player && s.paused);
    show(c,GSP_TOY_BIND_PAUSE,player && !s.paused && !s.prompt && !loading);
    show(c,GSP_TOY_BIND_FINISH,still && s.mic==RECORDING);
    show(c,GSP_TOY_BIND_RED,still && s.mic==RECORDING && ((now-c->entered)/480)%2==0);
    const bool fallback=(page==ASK || (c->page.active && c->page.from==ASK)) && !c->bear.image;
    show(c,GSP_TOY_BIND_BACKUP,fallback && c->bear.pose==SPEAKING);
    show(c,GSP_TOY_BIND_EARS,fallback && c->bear.pose==LISTENING);
    show(c,GSP_TOY_BIND_PONDER,fallback && c->bear.pose==THINKING);
}

// Fixed-point smoothstep. Both native GSP page groups move from the same
// sample, so the seam stays closed even when a video decode delays a tick.
static int ease(int start,int end,unsigned age,unsigned duration)
{
    if (age>=duration) return end;
    int t=(int)(age*256/duration);
    int fraction=t*t*(768-2*t)/256;
    return start+(end-start)*fraction/65536;
}

static unsigned rock(unsigned age,unsigned half_period,int steps)
{
    unsigned t=age%(2*half_period);
    if (t>half_period) t=2*half_period-t;
    return (unsigned)(ease(0,steps*100,t,half_period)+50)/100;
}

// Closed mouth, ear raised, paw under chin. The eight rendered steps
// between each pair form a cycle with one unambiguous shortest direction.
static const unsigned anchors[]={0,8,18};

static unsigned position(unsigned index)
{
    if (index<FIRST_TRANSITION) return index<8 ? 0 : index<18 ? LEG : 2*LEG;
    unsigned step=index-FIRST_TRANSITION;
    return (step/BETWEEN)*LEG+step%BETWEEN+1;
}

static unsigned approach(unsigned from,unsigned to,unsigned stride)
{
    if (from+stride<to) return from+stride;
    if (to+stride<from) return from-stride;
    return to;
}

static unsigned transition(unsigned index,unsigned target)
{
    unsigned pos=position(index);
    if (index<FIRST_TRANSITION) {
        // Gently settle a head tilt or open mouth before leaving its pose.
        unsigned base=anchors[pos/LEG];
        if (index==7 || index==17) return index-1;
        if (index==6 || index==16) return base;
        if (index!=base) return approach(index,base,2);
    }
    // Advance from the frame actually on the glass. An interruption can
    // reverse the current move or continue through the nearest anchor.
    unsigned distance=(target+LOOP-pos)%LOOP;
    unsigned next=(pos+(distance<=LOOP/2 ? 1 : LOOP-1))%LOOP;
    if (!(next%LEG)) return anchors[next/LEG];
    return FIRST_TRANSITION+(next/LEG)*BETWEEN+next%LEG-1;
}

static unsigned pose_frame(const bear_t *b,unsigned now)
{
    unsigned target=(b->pose-SPEAKING)*LEG;
    if (!b->image) return anchors[target/LEG];
    if (position(b->index)!=target) return transition(b->index,target);
    unsigned age=now-b->since;
    if (b->pose==THINKING) return approach(b->index,18+rock(age,880,5),1);
    if (b->pose==LISTENING) {
        // Frames 16 and 17 have the head angle of frame 8.
        unsigned blink=age%4320;
        bool neutral=b->index==8 || b->index>=16;
        if (neutral && blink>=2100 && blink<2280) return blink>=2160 && blink<2220 ? 17 : 16;
        return approach(b->index>=16 ? 8 : b->index,8+rock(age,1080,7),1);
    }
    unsigned level=b->preparing ? 0 : port_voice_level();
    unsigned mouth=b->index<=5 ? b->index : 0;
    unsigned blink=age%3200;
    if (!level && !mouth && blink>=2240 && blink<2420)
        return blink>=2300 && blink<2360 ? 7 : 6;
    // The speaker meter already applies a noise floor and a decay. Lift soft
    // syllables and bound both attack and release to two shapes per frame.
    unsigned open=level ? 2u+(level>=VOICE_MID)+(level>=VOICE_STRONG)+(level>=VOICE_PEAK) : 0;
    return approach(mouth,open,2);
}

static void bear_step(struct app_hello *c,unsigned now)
{
    bear_t *b=&c->bear;
    if (toy_page(c->state)!=ASK) {
        if (!c->page.active) *b=(bear_t){0};
        return;
    }
    // Use synthesis time to lower the paw. The speaker meter may still
    // reflect the previous utterance, so keep the mouth shut until playback.
    b->preparing=c->state.mic==COMMAND && port_preparing_reply();
    pose_t pose=c->state.mic!=COMMAND || b->preparing ? SPEAKING :
                port_thinking() ? THINKING : LISTENING;
    bool changed=b->pose!=pose;
    b->pose=pose;
    bool aligning=b->image && b->index<FIRST_TRANSITION &&
                  position(b->index)!=(pose-SPEAKING)*LEG;
    unsigned period=b->retry || aligning ? RETRY_MS : POSE_MS;
    bool expired=b->retry && b->image && now-b->held_since>=POSE_GRACE_MS;
    if (!changed && !expired && now-b->sampled<period) return;
    b->sampled=now;
    unsigned index=pose_frame(b,now);
    if (b->image && b->index==index) {
        b->retry=false;
        return;
    }
    const uint16_t *pixels=c->bear_canvas ? port_bear(index) : NULL;
    if (pixels) {
        if (!b->image || (position(index)==(pose-SPEAKING)*LEG &&
                          position(b->index)!=position(index))) b->since=now;
        // Absorb one late decoder tick without dropping an intermediate pose.
        if (b->retry && b->image && b->index>=FIRST_TRANSITION && index>=FIRST_TRANSITION)
            b->sampled-=TICK_MS;
        b->retry=false;
        b->index=index;
        b->image=pixels;
    } else {
        if (!b->retry) b->held_since=now;
        b->retry=true;
        if (expired) b->image=NULL;
        else if (b->image || !changed) return;
    }
    if (c->bear_canvas && esp_gsp_canvas_invalidate(c->ui,GSP_TOY_BIND_BEAR)!=ESP_GSP_OK)
        fprintf(stderr,"Bear refresh failed\n");
    controller_paint(c,now);
}

// The compositor also calls us for narrow clipped tiles during a slide.
// Only coalesce rows when both source and target have the exact same stride.
static bool full_rows(const esp_gsp_canvas_surface_t *region, const uint16_t *image)
{
    if (!image || region->width!=WIDTH || region->stride_bytes!=WIDTH*sizeof(*image)) return false;
    memcpy(region->pixels,image+region->y*WIDTH,region->height*region->stride_bytes);
    return true;
}

static void draw_bear(const esp_gsp_canvas_surface_t *region,void *ctx)
{
    struct app_hello *c=ctx;
    if (region->pixel_format!=ESP_GSP_CANVAS_PIXEL_RGB565 ||
        region->x+region->width>WIDTH || region->y+region->height>HEIGHT) return;
    const bear_t *b=&c->bear;
    if (full_rows(region,b->image)) {
        caption_draw(&c->caption,region);
        return;
    }
    const uint16_t colors[]={0xff73,0xff73,0x9f1b,0xb59f};
    for (int row=0;row<region->height;row++) {
        uint16_t *dest=(uint16_t *)((uint8_t *)region->pixels+row*region->stride_bytes);
        if (b->image) {
            const uint16_t *src=b->image+(region->y+row)*WIDTH+region->x;
            memcpy(dest,src,region->width*sizeof(*dest));
        } else {
            for (int x=0;x<region->width;x++) dest[x]=colors[b->pose];
        }
    }
    caption_draw(&c->caption,region);
}

static void page_step(struct app_hello *c,unsigned now)
{
    if (!c->page.active) return;
    const screen_t from=c->page.from, to=layer(c->state);
    // The lab is left of home. Enter and leave it on the same side.
    const int travel=((to==HOUSE)!=c->page.laboratory) ? -WIDTH : WIDTH;
    const unsigned age=now-c->page.started;
    const int x=ease(c->page.origin,-travel,age,c->page.duration);
    if (age>=c->page.duration || set_x[from](c->ui,x) || set_x[to](c->ui,x+travel)) {
        if (age<c->page.duration) fprintf(stderr,"Page motion unavailable\n");
        c->page.active=false;
        show(c,layers[from],false);
        int old_error=set_x[from](c->ui,0);
        int new_error=set_x[to](c->ui,0);
        if (old_error || new_error) fprintf(stderr,"Page reset failed\n");
    }
    controller_paint(c,now);
}

static void invalidate(struct app_hello *c)
{
    esp_gsp_err_t err=esp_gsp_canvas_invalidate(c->ui,GSP_TOY_BIND_FILM);
    if (err!=ESP_GSP_OK) fprintf(stderr,"Video invalidation error %d\n",err);
}

void redraw_activity(struct app_hello *c)
{
    if (c->settings.visible) settings_draw(&c->settings,c->pixels,&c->caption);
    else if (c->state.screen==LABORATORY) activity_lab(c,IGNORE);
    else if (c->state.screen==LESSON) lesson_draw(&c->lesson,c->pixels,port_now());
    invalidate(c);
}

static bool browsing(action_t action)
{
    return action==BROWSE || action==BROWSE_MUSIC || action==BROWSE_MESSAGES || action==BROWSE_PHOTOS;
}

static void update_gallery(struct app_hello *c,toy_t old,action_t action)
{
    toy_t s=c->state;
    if (!c->pixels) return;
    bool focus=s.fx==PLAY && action!=FINISHED;
    bool changed=gallery_player(&c->gallery,s,c->pixels,focus);
    if (toy_page(s)!=GALLERY) return;
    if (browsing(action) || toy_page(old)!=GALLERY) {
        action_t kind=action==BROWSE_MUSIC ? MUSIC : action==BROWSE_MESSAGES ? LISTEN :
                      action==BROWSE_PHOTOS ? PHOTO : action==BROWSE ? VIDEO : toy_media_kind(s);
        gallery_open(&c->gallery,kind,c->pixels,c->entered,toy_page(old)==MOVIE);
        c->film=(film_t){.ready=true};
        changed=true;
    }
    if (changed) invalidate(c);
}

static void change_view(struct app_hello *c,toy_t old,action_t action)
{
    const toy_t s=c->state;
    bool moved=toy_page(s)!=toy_page(old);
    // A background track can end mid-drag. Its completion changes only the
    // audio rows. Keep the contact so release can finish the pending slide.
    if (action==FINISHED && !moved && toy_audio(old) && toy_audio(s)) {
        update_gallery(c,old,action);
        return;
    }
    // A prompt can end between touch-down and release. Keep a stable home
    // or bear target across the voice handoff. A drag or a page change must
    // consume the contact until release to avoid tapping the new content.
    const gesture_t g=c->gesture;
    bool stable=g.down && !g.moved && !moved && !c->ignore_press &&
                (g.hit==HOME || g.hit==WAKE) && toy_hit(s,g.x,g.y)==g.hit;
    if (!stable) {
        if (g.down) c->ignore_press=true;
        c->gesture=(gesture_t){0};
    }
    c->controls=action==RESUME;
    c->revealed=c->entered;
    if (s.screen==REC && old.screen!=REC) c->return_to_ask=toy_page(old)==ASK;
    if (toy_page(s)==HOUSE) c->return_to_ask=false;
    update_gallery(c,old,action);
    if (layer(s)!=layer(old)) {
        if (c->page.active && set_x[c->page.from](c->ui,0)) fprintf(stderr,"Page reset failed\n");
        int drag=toy_page(s)==HOUSE ? c->page.drag : 0;
        c->page=(page_t){.active=true,.from=layer(old),.started=c->entered,.origin=drag,
                         .laboratory=s.screen==LABORATORY || old.screen==LABORATORY,
                         .duration=PAGE_MS-120*drag/WIDTH};
        if (s.screen==MOVIE && old.screen!=MOVIE) c->film=(film_t){0};
        if (toy_page(s)==ASK) c->bear=(bear_t){0};
    }
    // Position the incoming page before the first canvas update makes it visible.
    if (moved) page_step(c,c->entered);
    if ((s.screen==MOVIE && s.fx==PLAY) || (s.photo_clip && old.photo_clip!=s.photo_clip)) {
        // Leave the chosen gallery page on screen while the first frame arrives.
        c->gallery.direction=0;
        int dir=action==NEXT ? -1 : action==PREV ? 1 : 0;
        c->film=(film_t){.ready=c->film.ready,.waiting=true,.direction=dir,
                         .offset=dir ? c->film.offset : 0,.origin=c->film.offset,
                         .started=c->entered};
    } else if (s.screen==MOVIE && !c->film.moving && !c->film.waiting && c->film.offset) {
        c->film.offset=0;
        invalidate(c);
    }
    controller_paint(c,c->entered);
}

static void dispatch(struct app_hello *, action_t, unsigned);

static void route_event(struct app_hello *c, action_t action, unsigned token, unsigned clip)
{
    const toy_t old=c->state;
    if ((old.screen==LESSON || old.screen==LABORATORY) && action!=HOME) return;
    if (action==SET_VOLUME && old.screen!=REC) {
        preferences_t next=c->settings.value;
        if (clip>=1 && clip<=85) next.volume=(int)clip;
        if (clip<1 || clip>85 || !prefs_apply(next,true)) action=SERVICE_ERROR;
        else c->settings.value=next;
        clip=0;
    }
    if (action==LISTEN && clip>=RECORDING_BASE && toy_recording_index(clip,port_messages())<0)
        action=NOT_FOUND;
    screen_t target=old.screen;
    if (action>=VIDEO && action<=LISTEN) target=(screen_t)(action-VIDEO+MOVIE);
    if (action==VIDEO && !clip) clip=port_item(VIDEO,0,0);
    if (action==FINISHED && token==old.token && old.screen==SONG && toy_audio(old)) {
        unsigned next=port_item(MUSIC,old.clip,1);
        clip=next!=old.clip && next!=port_item(MUSIC,0,0) ? next : 0;
    }
    action_t kind=toy_media_kind(old);
    if (kind && (action==NEXT || action==PREV)) {
        int delta=action==NEXT ? 1 : -1;
        clip=kind==LISTEN ? gallery_voice_item(&c->gallery,old.clip,delta) : port_item(kind,old.photo_clip ? old.photo_clip : old.clip,delta);
    }
    int tracks=target==MOVIE ? 0 : port_tracks(target);
    toy_t next=toy_select(old,action,token,tracks,clip);
    bool navigation=toy_page(next)!=toy_page(old) || old.photo_clip!=next.photo_clip || browsing(action);
    if (next.fx==IDLE && !navigation && old.mic==next.mic && next.ended==old.ended && old.prompt==next.prompt &&
        old.wake_after_save==next.wake_after_save) return;
    if ((next.screen==LESSON || next.screen==LABORATORY) && !c->pixels) return;
    next=music_transition(&c->gallery.player.music,old,action,next);
    if (c->story.active && next.screen!=LABORATORY) c->story=(story_t){0};
    c->state=next;
    c->entered=port_now();
    change_view(c,old,action);
    printf("toy screen=%d action=%d fx=%d mic=%d track=%d paused=%d token=%u\n",
           next.screen,action,next.fx,next.mic,next.track,next.paused,next.token);
    fflush(stdout);
    // A final audio completion can coincide with a wake. Keep listening on
    // the same recognition route instead of cancelling a command in flight.
    if (next.fx==IDLE && old.mic==next.mic && !navigation) return;
    if (((toy_page(next)==MOVIE || toy_page(next)==GALLERY) && !c->pixels) || (!port_effect(next) && next.fx!=STOP)) {
        dispatch(c,FAILED,next.token);
        return;
    }
    if (next.screen==LABORATORY || next.screen==LESSON) {
        c->film=(film_t){.ready=true};
        if (next.screen==LABORATORY) activity_lab(c,action);
        else if (!lesson_start(&c->lesson,port_now())) {
            fprintf(stderr,"Reading library unavailable\n");
            dispatch(c,HOME,0);
            return;
        }
        redraw_activity(c);
    }
    // Apply the microphone route first. A late result for the old route
    // cannot start a thinking animation or delay the start of recording.
    bear_step(c,port_now());
}

static void dispatch(struct app_hello *c, action_t action, unsigned token)
{
    route_event(c,action,token,0);
}

static void edge_back(struct app_hello *c,int dx,bool pressed)
{
    int offset=dx>0 ? dx : 0;
    c->page.drag=offset;
    if (!pressed && offset>=SWIPE_PX) {
        dispatch(c,HOME,0);
    } else if (!pressed) {
        c->page=(page_t){.active=true,.from=HOUSE,.started=port_now(),
                         .origin=offset-WIDTH,.duration=100};
        page_step(c,c->page.started);
    } else {
        if (set_x[HOUSE](c->ui,offset-WIDTH) || set_x[MOVIE](c->ui,offset))
            fprintf(stderr,"Back gesture unavailable\n");
        controller_paint(c,port_now());
    }
}

static void gallery_swipe(struct app_hello *c,int dx,int dy,bool pressed)
{
    gesture_t *g=&c->gesture;
    if (!g->locked) {
        bool horizontal=abs(dx)*2>=abs(dy)*3;
        if (!horizontal && abs(dy)*2<abs(dx)*3) return;
        g->horizontal=horizontal;
        g->back=horizontal && g->x<=EDGE_PX && dx>0;
        g->locked=true;
    }
    if (g->back) {
        edge_back(c,dx,pressed);
        return;
    }
    int delta=g->horizontal ? dx : dy;
    if (gallery_drag(&c->gallery,c->pixels,c->spare,delta,g->horizontal,pressed,port_now()))
        invalidate(c);
}

static void swipe(struct app_hello *c,int dx,int dy,bool pressed)
{
    bool vertical=abs(dy)*2>=abs(dx)*3;
    if (!pressed && abs(dx)*2>=abs(dy)*3) {
        if (toy_page(c->state)==HOUSE && abs(dx)>=SWIPE_PX) {
            dispatch(c,dx>0 ? OPEN_LAB : BROWSE_MESSAGES,0);
            return; // Don't apply the same swipe again inside the newly opened gallery.
        }
        if (toy_page(c->state)==LESSON && c->gesture.x<=EDGE_PX && dx>=SWIPE_PX)
            dispatch(c,HOME,0);
    }
    if (toy_page(c->state)==GALLERY) {
        gallery_swipe(c,dx,dy,pressed);
        return;
    }
    screen_t page=toy_page(c->state);
    if ((page==SONG || page==MESSAGES) && !c->state.prompt) {
        if (!pressed && vertical && abs(dy)>=SWIPE_PX) dispatch(c,dy<0 ? NEXT : PREV,0);
        return;
    }
    film_t *f=&c->film;
    if (toy_page(c->state)!=MOVIE || c->state.prompt || !f->ready || f->waiting || f->moving) return;
    if (pressed) {
        int distance=abs(dy);
        // Resist near the edge while the adjacent stream has no decoded frame.
        if (distance>SWIPE_PX) distance=SWIPE_PX+(distance-SWIPE_PX)/4;
        int offset=vertical ? (dy<0 ? -distance : distance) : 0;
        if (offset==f->offset) return;
        f->offset=offset;
        invalidate(c);
        return;
    }
    if (vertical && abs(dy)>=SWIPE_PX) dispatch(c,dy<0 ? NEXT : PREV,0);
    if (f->offset && !f->waiting) {
        f->moving=true;
        f->origin=f->offset;
        f->started=port_now();
    }
}

static void highlight(struct app_hello *c,unsigned clip)
{
    gesture_t *g=&c->gesture;
    if (!clip && !g->marked) return;
    gallery_mark(&c->gallery,c->pixels,clip ? clip : g->marked,clip!=0);
    g->marked=clip;
    invalidate(c);
}

static void select_tile(struct app_hello *c,int x,int y,unsigned now)
{
    const gesture_t *g=&c->gesture;
    if (!c->gallery.page.list->count) {
        if (x<=103 && y<=103 && g->x<=103 && g->y<=103) dispatch(c,HOME,0);
        else if (x>=127 && x<=353 && y>=397 && y<=463 &&
                 g->x>=127 && g->x<=353 && g->y>=397 && g->y<=463) dispatch(c,OPEN_FAMILY,0);
        return;
    }
    unsigned clip=gallery_hit(&c->gallery,x,y);
    if (!clip || clip!=g->marked) {
        highlight(c,0);
        return;
    }
    c->has_tapped=true;
    c->last_tap=now;
    action_t kind=c->gallery.page.list->kind;
    if (kind==MUSIC || kind==LISTEN) highlight(c,0);
    route_event(c,kind,0,clip);
}

static void back(struct app_hello *c)
{
    toy_t s=c->state;
    action_t target=HOME;
    if (toy_page(s)==MOVIE) target=s.photo ? BROWSE_PHOTOS : BROWSE;
    else if (c->return_to_ask && (s.screen==REC || s.screen==MESSAGES)) target=RETURN_ASK;
    dispatch(c,target,0);
}

static void release(struct app_hello *c,int x,int y)
{
    unsigned now=port_now();
    action_t hit=toy_hit(c->state,x,y);
    if (hit!=c->gesture.hit) { highlight(c,0); return; }
    if (toy_page(c->state)==MOVIE) {
        if (hit==HOME && (c->film.waiting || c->state.prompt)) { back(c); return; }
        // Wake can pause a stream before its first frame. Allow resuming it.
        if (c->film.moving || c->state.prompt || (c->film.waiting && hit!=RESUME)) return;
        if (!hit || (hit==HOME && !c->controls && !c->state.paused)) {
            c->controls=true;
            c->revealed=now;
            controller_paint(c,now);
            return;
        }
    }
    if (!hit || (c->has_tapped && now-c->last_tap<TAP_MS)) {
        highlight(c,0);
        return;
    }
    if (hit==FINISH && now-c->entered<650) return;
    if (hit==VIDEO) {
        select_tile(c,x,y,now);
        return;
    }
    if (hit==MUSIC && c->pixels && port_item(MUSIC,0,0)) hit=BROWSE_MUSIC;
    c->has_tapped=true;
    c->last_tap=now;
    if (hit==PICK) {
        if (lesson_tap(&c->lesson,x,y,now)) redraw_activity(c);
    } else if (hit==HOME) back(c);
    else dispatch(c,hit,0);
}

// Capture a whole lab contact before the media swipe recognizer sees it.
void controller_home(struct app_hello *c) { dispatch(c,HOME,0); }

static void sample(esp_gsp_handle_t ui, int32_t x, int32_t y, bool pressed, void *ctx)
{
    (void)ui;
    struct app_hello *c=ctx;
    if (pressed && settings_wake(&c->settings,port_now())) c->ignore_press=true;
    if (c->ignore_press) { c->ignore_press=pressed; return; }
    if (!c->started || c->page.active) {
        // A repeated pressed sample after the transition is still part of
        // this contact. Only a fresh touch can select the newly visible row.
        c->ignore_press=pressed;
        return;
    }
    if (c->settings.visible || c->state.screen==LABORATORY) {
        activity_touch(c,x,y,pressed);
        return;
    }
    gesture_t *g=&c->gesture;
    if (!g->down) {
        if (pressed) {
            action_t hit=toy_hit(c->state,x,y);
            bool sliding=hit==VIDEO && c->gallery.direction;
            *g=(gesture_t){.down=true,.x=x,.y=y,.started=port_now(),
                           .hit=hit,.outside=sliding || !toy_on_panel(x,y)};
            if (hit==VIDEO && !g->outside) highlight(c,gallery_hit(&c->gallery,x,y));
        }
        return;
    }
    if (g->outside) { g->down=pressed; return; }
    // Clamp off-panel motion so a fast swipe ending beyond the glass is safe.
    int dx=(x<0 ? 0 : x>=WIDTH ? WIDTH-1 : x)-g->x;
    int dy=(y<0 ? 0 : y>=HEIGHT ? HEIGHT-1 : y)-g->y;
    g->down=pressed;
    if (abs(dx)>TAP_SLOP || abs(dy)>TAP_SLOP) g->moved=true;
    if (g->moved) {
        highlight(c,0);
        swipe(c,dx,dy,pressed);
    } else if (!pressed) release(c,x,y);
}

static void reflect_line(uint16_t *dest, const uint16_t *src, unsigned width)
{
    // Two independent RGB565 lanes. memcpy permits half-word aligned tiles.
    unsigned x=0;
    for (;x+1<width;x+=2) {
        uint32_t pair;
        memcpy(&pair,src+x,sizeof pair);
        pair=((pair&UINT32_C(0xf7def7de))>>1)+UINT32_C(0x10831083);
        memcpy(dest+x,&pair,sizeof pair);
    }
    if (x<width) dest[x]=((src[x]&0xf7de)>>1)+0x1083;
}

static void draw(const esp_gsp_canvas_surface_t *region, void *ctx)
{
    struct app_hello *c=ctx;
    if (region->pixel_format!=ESP_GSP_CANVAS_PIXEL_RGB565 ||
        region->x+region->width>WIDTH || region->y+region->height>HEIGHT) return;
    if (toy_page(c->state)==GALLERY && c->gallery.direction) {
        gallery_draw(region,&c->gallery,c->pixels,c->spare);
        return;
    }
    const film_t f=c->settings.visible ? (film_t){.ready=true} : c->film;
    bool changing=f.moving && f.direction;
    const uint16_t *front=changing ? c->spare : c->pixels;
    if (f.ready && !f.offset && full_rows(region,front)) return;
    for (int row=0;row<region->height;row++) {
        uint16_t *dest=(uint16_t *)((uint8_t *)region->pixels+row*region->stride_bytes);
        if (!f.ready) {
            for (int x=0;x<region->width;x++) dest[x]=POSTER_COLOR;
            continue;
        }
        int y=region->y+row-f.offset;
        if (y>=0 && y<HEIGHT) {
            memcpy(dest,front+y*WIDTH+region->x,region->width*sizeof(*dest));
        } else if (changing) {
            y=(y+HEIGHT)%HEIGHT;
            memcpy(dest,c->pixels+y*WIDTH+region->x,region->width*sizeof(*dest));
        } else {
            // No incoming frame yet. Extend a dim reflection of the edge.
            y=y<0 ? -1-y : 2*HEIGHT-1-y;
            const uint16_t *src=front+y*WIDTH+region->x;
            reflect_line(dest,src,region->width);
        }
    }
}

static void movie_step(struct app_hello *c,unsigned now)
{
    film_t *f=&c->film;
    bool swap=f->waiting && f->ready && f->direction && c->spare;
    bool fresh=false;
    if (c->state.photo_clip) {
        const uint16_t *still=f->waiting ? port_photo(c->state.photo_clip) : NULL;
        if (still) {
            memcpy(swap ? c->spare : c->pixels,still,WIDTH*HEIGHT*sizeof(*still));
            fresh=true;
        }
    } else fresh=!c->state.prompt && port_frame(swap ? &c->spare : &c->pixels);
    if (fresh && f->waiting) {
        f->ready=true;
        f->waiting=false;
        if (swap) {
            uint16_t *old=c->pixels;
            c->pixels=c->spare;
            c->spare=old;
            f->moving=true;
            f->origin=f->offset;
            f->started=now;
        } else {
            *f=(film_t){.ready=true};
        }
        controller_paint(c,now);
    }
    if (f->waiting && f->direction && f->ready && c->spare) {
        // Continue the drag with a decelerating coast during stream startup.
        // Never expose more than a third of the reflection. The first new
        // frame takes over at exactly the last presented position.
        unsigned elapsed=now-f->started;
        unsigned t=elapsed<COAST_MS ? COAST_MS-elapsed : 0;
        int travel=HEIGHT/3-abs(f->origin);
        if (travel>0) {
            int offset=f->origin+f->direction*(travel-travel*(int)(t*t)/(COAST_MS*COAST_MS));
            fresh|=offset!=f->offset;
            f->offset=offset;
        }
    }
    if (f->moving) {
        unsigned duration=f->direction ? SWAP_MS : RETURN_MS;
        unsigned age=now-f->started;
        f->offset=ease(f->origin,f->direction*HEIGHT,age,duration);
        if (age>=duration) *f=(film_t){.ready=true};
        fresh=true;
    }
    if (fresh) invalidate(c);
    if (c->controls && now-c->revealed>=CONTROLS_MS && !c->gesture.down) {
        c->controls=false;
        controller_paint(c,now);
    }
}

static void tick(esp_gsp_handle_t ui, void *ctx)
{
    (void)ui;
    struct app_hello *c=ctx;
    if (!c->started) {
        c->started=true;
        c->state=toy_start();
        c->entered=port_now();
        if (!port_effect(c->state)) dispatch(c,FINISHED,c->state.token);
    }
    input_t input=port_input();
    if (input.action==WAKE && (toy_page(c->state)!=HOUSE || c->settings.visible)) input.action=IGNORE;
    if (input.action==WAKE) settings_wake(&c->settings,port_now());
    if (prefs_key()) {
        settings_wake(&c->settings,port_now());
        c->settings.pending=true;
    }
    if (input.action) route_event(c,input.action,input.token,input.clip);
    unsigned now=port_now();
    gesture_t g=c->gesture;
    if (g.down && !g.moved && g.hit==WAKE && now-g.started>=WAKE_HOLD_MS) {
        c->ignore_press=true;
        dispatch(c,WAKE,0);
        now=port_now();
    }
    const unsigned age=now-c->entered;
    const toy_t s=c->state;
    if (s.mic==RECORDING && age>=20500) dispatch(c,AUTO_STOP,s.token);
    // A quiet capture reports TIMEOUT explicitly. The watchdog means a
    // missing result, not silence or an ambiguous catalog match.
    else if (s.mic==COMMAND && age>=COMMAND_MS &&
             (age>=PROCESSING_MS || (!port_thinking() && !port_preparing_reply())))
        dispatch(c,SERVICE_ERROR,0);
    else if ((s.saving && age>6000) || (s.prompt && age>12500)) dispatch(c,FAILED,s.token);
    else if (s.ended && !toy_audio(s) && s.mic!=COMMAND && age>12000) dispatch(c,HOME,0);
    now=port_now();
    page_step(c,now);
    if (activity_tick(c,now)) return;
    if (c->bear_canvas && caption_update(&c->caption,c->state,now) &&
        esp_gsp_canvas_invalidate(c->ui,GSP_TOY_BIND_BEAR)!=ESP_GSP_OK)
        fprintf(stderr,"Caption refresh failed\n");
    bear_step(c,now);
    if (toy_page(c->state)==MOVIE && c->pixels) movie_step(c,now);
    if (toy_page(c->state)==LESSON && lesson_step(&c->lesson,now)) redraw_activity(c);
    if (toy_page(c->state)==GALLERY && c->pixels) {
        if (c->gallery.direction) {
            if (gallery_step(&c->gallery,&c->pixels,&c->spare,now)) invalidate(c);
        } else if (!c->gesture.down && gallery_refresh(&c->gallery,c->pixels,now)) invalidate(c);
    }
    if (now-c->last_blink>=120) {
        controller_paint(c,now);
        c->last_blink=now;
    }
}

esp_gsp_err_t app_hello_create(esp_gsp_handle_t ui, app_hello_handle_t *out)
{
    if (!ui || !out) return ESP_GSP_ERR_INVALID_ARG;
    *out=NULL;
    struct app_hello *c=calloc(1,sizeof(*c));
    if (!c) return ESP_GSP_ERR_NO_MEM;
    c->ui=ui;
    c->visible=UINT32_C(1)<<GSP_TOY_BIND_HOME;
    c->pixels=port_pixels();
    if (!port_init()) fprintf(stderr,"Audio or media library unavailable\n");
    c->settings=(settings_t){.value=prefs_load(),.activity=port_now()};
    lab_prepare(&c->lab,prefs_seed());
    if (c->pixels) c->spare=port_pixels();
    esp_gsp_err_t err=esp_gsp_set_pointer_observer(ui,sample,c);
    if (err==ESP_GSP_OK && c->pixels) {
        err=esp_gsp_canvas_set_draw_cb(ui,GSP_TOY_BIND_FILM,draw,c);
    }
    if (err==ESP_GSP_OK) {
        c->bear_canvas=esp_gsp_canvas_set_draw_cb(ui,GSP_TOY_BIND_BEAR,draw_bear,c)==ESP_GSP_OK;
        if (!c->bear_canvas) fprintf(stderr,"Using static voice pictures\n");
        // Reserve the decoder working set before app_link_start can fill
        // PSRAM. A miss is expected while the worker prepares the first pose.
        caption_init(&c->caption);
        c->gallery.player.font=&c->caption;
        if (c->bear_canvas) {
            (void)port_bear(0);
        }
        c->timer=esp_gsp_timer_create(ui,TICK_MS,tick,c);
        if (!c->timer) err=ESP_GSP_ERR_NO_MEM;
    }
    *out=c;
    return err;
}

esp_gsp_err_t app_hello_destroy(app_hello_handle_t *out)
{
    if (!out || !*out) return ESP_GSP_ERR_INVALID_ARG;
    struct app_hello *c=*out;
    esp_gsp_err_t err=esp_gsp_set_pointer_observer(c->ui,NULL,NULL);
    if (err==ESP_GSP_OK && c->timer) err=esp_gsp_timer_delete(c->ui,c->timer);
    if (err==ESP_GSP_OK && c->bear_canvas) err=esp_gsp_canvas_stop(c->ui,GSP_TOY_BIND_BEAR);
    if (err==ESP_GSP_OK && c->pixels) err=esp_gsp_canvas_stop(c->ui,GSP_TOY_BIND_FILM);
    if (err==ESP_GSP_OK) {
        lesson_dispose(&c->lesson);
        port_close();
        free(c->spare);
        free(c->pixels);
        free(c);
        *out=NULL;
    }
    return err;
}
