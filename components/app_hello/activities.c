// SPDX-License-Identifier: Apache-2.0
#include "controller.h"
#include <stdlib.h>
#include "lab/guide.h"
#include "lab/progress.h"

static void save_award(struct app_hello *c,int page)
{
    if (lab_progress(c->awards,page)) c->unsaved_awards&=~(1u<<page);
    else {
        c->unsaved_awards|=1u<<page;
        fprintf(stderr,"Lab award kept in memory\n");
    }
}

void activity_lab(struct app_hello *c,action_t enter)
{
    lab_t *g=&c->lab;
    if (enter==OPEN_STORY) {
        story_begin(&c->story,c->entered);
        return;
    }
    if (c->story.active) {
        story_draw(&c->story,&c->caption,c->pixels);
        return;
    }
    if (enter==OPEN_FAMILY) {
        bool ok=lab_card(&c->family_card,false);
        lab_family(g,c->entered,ok ? c->family_card : UINT32_MAX);
        return;
    }
    if (enter) {
        lab_welcome(g,c->entered);
        if (!lab_progress(c->awards,0)) fprintf(stderr,"Lab progress unavailable\n");
        for (int i=1;i<=LAB_ENGINEER;i++)
            if (c->unsaved_awards&(1u<<i)) save_award(c,i);
        memcpy(g->completed,c->awards,sizeof c->awards);
        return;
    }
    if (g->family.save) {
        g->family.save=false;
        g->family.save_failed=!lab_card(&g->family.card,true);
        if (!g->family.save_failed) c->family_card=g->family.card;
    }
    if (lab_earned(g)) {
        uint32_t bit=1u<<(g->level-1);
        if (!(g->completed[g->page]&bit)) {
            c->awards[g->page]|=bit;
            save_award(c,g->page);
            g->completed[g->page]=c->awards[g->page];
        }
    }
    lab_draw(g,c->pixels);
    lab_labels(g,&c->caption,c->pixels);
}

enum { TAP_MS=115, TAP_SLOP=18 };

// A drag that ends on Back must never close the experiment.
static void lab_contact(struct app_hello *c,int x,int y,bool pressed)
{
    gesture_t *g=&c->gesture;
    unsigned now=port_now();
    if (!g->down) {
        if (!pressed) return;
        if (!toy_on_panel(x,y) || (c->has_tapped && now-c->last_tap<TAP_MS)) {
            c->ignore_press=true;
            return;
        }
        *g=(gesture_t){.x=x,.y=y,.hit=toy_hit(c->state,x,y)};
    }
    g->down=pressed;
    if (!toy_on_panel(x,y) || abs(x-g->x)>TAP_SLOP || abs(y-g->y)>TAP_SLOP)
        g->moved=true;
    if (!pressed) {
        c->has_tapped=true;
        c->last_tap=now;
    }
    if (g->hit==HOME) {
        if (!pressed && !g->moved && toy_hit(c->state,x,y)==HOME) {
            if (lab_back(&c->lab,now)) redraw_activity(c);
            else controller_home(c);
        }
    } else if (lab_pointer(&c->lab,x,y,pressed,now)) redraw_activity(c);
}

static void refresh(struct app_hello *c)
{
    redraw_activity(c);
    controller_paint(c,port_now());
}

static void story_contact(struct app_hello *c,int x,int y,bool pressed)
{
    story_t *s=&c->story;
    gesture_t *g=&c->gesture;
    unsigned now=port_now();
    story_hit_t hit=toy_on_panel(x,y) ? story_hit(s,x,y) : STORY_NONE;
    if (!g->down) {
        if (!pressed) return;
        if (c->has_tapped && now-c->last_tap<180) {
            c->ignore_press=true;
            return;
        }
        *g=(gesture_t){.x=x,.y=y,.down=true};
        s->pressed=hit;
        if (hit) redraw_activity(c);
        return;
    }
    // A child can hold an illustration, or leave it to cancel the gesture.
    story_hit_t target=s->pressed;
    if (hit!=target) {
        s->pressed=STORY_NONE;
        if (target) redraw_activity(c);
    }
    if (pressed) return;
    *g=(gesture_t){0};
    s->pressed=STORY_NONE;
    if (!target || hit!=target) return;
    c->has_tapped=true;
    c->last_tap=now;
    if (target==STORY_HOME) controller_home(c);
    else if (story_choose(s,target,now)) redraw_activity(c);
}

void activity_touch(struct app_hello *c,int x,int y,bool pressed)
{
    if (!c->settings.visible && c->story.active) story_contact(c,x,y,pressed);
    else if (!c->settings.visible) lab_contact(c,x,y,pressed);
    else if (settings_contact(&c->settings,x,y,pressed)) {
        if (!c->settings.visible) port_settings(false,c->state);
        refresh(c);
    }
}

static void toggle(struct app_hello *c)
{
    settings_t *s=&c->settings;
    if (c->page.active || c->page.drag || c->gesture.down || s->target || c->state.saving) return;
    if (c->state.mic==RECORDING) return;
    screen_t from=toy_page(c->state);
    if (from!=HOUSE && from!=LABORATORY && from!=LESSON) {
        controller_home(c);
        return;
    }
    s->pending=false;
    s->visible=!s->visible;
    port_settings(s->visible,c->state);
    s->online=prefs_online();
    s->wifi=false;
    s->error=false;
    refresh(c);
}

bool activity_tick(struct app_hello *c,unsigned now)
{
    settings_t *s=&c->settings;
    if (s->pending && c->pixels) toggle(c);
    if (s->visible && s->online!=prefs_online()) {
        s->online=!s->online;
        refresh(c);
    }
    screen_t page=toy_page(c->state);
    lab_t *g=&c->lab;
    bool experiment=page==LABORATORY && !c->story.active && g->page!=LAB_MENU && !s->visible &&
                    !g->hint && !g->picker && !(advanced(g) && g->solved);
    bool busy=c->gesture.down || s->target || c->page.active || c->state.saving ||
              c->state.mic==RECORDING || c->state.mic==COMMAND || c->state.prompt ||
              (!s->visible && page==MOVIE && !c->state.paused && !c->state.photo);
    // Audio keeps its original screen even when the bear or a photo is visible.
    bool playing=(c->state.screen==SONG || c->state.screen==MESSAGES ||
                  (c->state.screen==MOVIE && !c->state.photo)) &&
                 !c->state.paused && !c->state.ended;
    settings_idle(s,now,busy,playing || c->unsaved_awards ||
                  port_thinking() || port_preparing_reply());
    bool active=experiment && !s->asleep && !g->family.enabled;
    int tilt=prefs_tilt(active);
    motion_sample_t axes=prefs_motion(active && g->page==LAB_BALANCE && g->level>=13 && g->level<=21);
    if (active && advanced(g)) {
        g->world.pitch=axes.pitch;
        g->world.turn=axes.turn;
        g->world.compass=axes.compass;
        g->world.pulse|=axes.pulse;
        if (abs(axes.pitch-c->last_pitch)>=12 || abs(axes.turn)>25 || axes.pulse) {
            s->activity=now;
            c->last_pitch=axes.pitch;
        }
    }
    if (s->visible || s->asleep) return true;
    if (c->story.active && story_tick(&c->story,now)) redraw_activity(c);
    if (experiment) {
        if (abs(tilt-s->last_tilt)>=12) {
            s->activity=now;
            s->last_tilt=tilt;
        }
        lab_motion(&c->lab,tilt);
        if (lab_tick(&c->lab,now)) redraw_activity(c);
    }
    return false;
}
