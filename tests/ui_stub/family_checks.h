// SPDX-License-Identifier: Apache-2.0
#pragma once

static void test_family_navigation(void)
{
    app_hello_handle_t ui=NULL;
    unsigned previous=movies;
    movies=0;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1);
    tap(233,72); tick(350);
    assert(state.screen==LABORATORY && state.mic==MUTE);
    uint16_t sky=point(20,122);
    tap(240,172); tick(350);
    assert(point(20,122)!=sky);
    tap(393,413); tick(350);
    tap(56,56); tick(350);
    assert(state.screen==HOUSE);
    tap(90,90); tick(350);
    assert(state.screen==GALLERY && point(35,56)!=point(240,0));
    tap(56,56); tick(350);
    assert(state.screen==HOUSE);
    tap(90,90); tick(350);
    tap(240,427); tick(350);
    assert(state.screen==LABORATORY && point(20,122)!=sky);
    tap(56,56); tick(350);
    tap(35,240); tick(350);
    assert(state.screen==LABORATORY);
    tap(126,196); tick(350);
    tap(56,56); tick(350);
    assert(state.screen==LABORATORY);
    tap(56,56); tick(350);
    assert(state.screen==HOUSE);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    movies=previous;
}

#include "reading/game.h"
const uint8_t *port_pictures(size_t *size) { *size=0; return NULL; }
const uint8_t *port_explore(size_t *size) { *size=0; return NULL; }
const uint8_t *port_course(size_t *size) { *size=0; return NULL; }
bool port_read_aloud(const reading_cue_t *cue) { (void)cue; return true; }
bool learning_result(const char *word,bool hint,bool preview) { (void)preview;(void)word;(void)hint;return true; }
size_t learning_deck(void *dst,size_t n,unsigned *rev) { (void)dst;(void)n;(void)rev;return 0; }

static bool missing_story;
const uint8_t *port_story_audio(size_t *size)
{
    static uint8_t cues[196001];
    static size_t count;
    if (!count) {
        FILE *file=fopen("media/story.bin","rb");
        assert(file);
        count=fread(cues,1,sizeof cues,file);
        assert(count>0 && feof(file) && !ferror(file) && !fclose(file));
    }
    *size=missing_story ? 0 : count;
    return missing_story ? NULL : cues;
}

static unsigned narration_stops;
void port_stop_narration(void) { ++narration_stops; }

static void test_story_fallback(app_hello_handle_t ui);

static void test_story_navigation(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1);
    tap(240,401); settle(400);
    assert(state.screen==LABORATORY && state.mic==MUTE);
    story_t *s=&ui->story;
    assert(s->active && !s->stage && !s->failed && s->frame>0);
    down(354,410);
    assert(s->pressed==STORY_RIGHT);
    down(126,400); up(354,410); settle(300);
    assert(!s->stage && s->pressed==STORY_NONE);
    down(352,405); settle(410); up(352,405);
    tap(128,400); // one held contact and a bounced second tap count once
    settle(200);
    assert(s->stage==1 && s->path==1);
    tap(128,390); settle(210);
    tap(128,56); settle(210);
    assert(s->stage==1 && s->path==1);
    tap(352,390); settle(210);
    tap(352,390); settle(210);
    tap(128,390); settle(210);
    assert(s->stage==4 && s->path==7 && !s->failed);
    tap(128,390); settle(210);
    assert(s->stage==4 && s->path==15);
    tap(352,390); settle(210);
    assert(!s->stage && !s->path);
    tap(50,47); settle(350);
    assert(state.screen==HOUSE && !s->active);
    test_story_fallback(ui);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    puts("Story · native touch, gestures, home, offline speech and visual fallback PASS");
}

static void test_story_fallback(app_hello_handle_t ui)
{
    story_t *s=&ui->story;
    missing_story=true;
    tap(240,401); settle(350);
    assert(s->active && s->failed);
    tap(128,390); settle(200);
    assert(s->stage==1 && s->failed);
    missing_story=false;
    tap(430,49); settle(240);
    assert(s->stage==1 && !s->failed);
    unsigned stopped=narration_stops;
    missing_story=true;
    tap(352,390); settle(210);
    assert(s->stage==2 && s->failed && narration_stops==stopped+1);
    missing_story=false;
    tap(50,47); settle(350);
    tap(240,72); settle(350);
    assert(!s->active && ui->lab.family.enabled);
    tap(56,56); settle(350);
}
