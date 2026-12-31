// SPDX-License-Identifier: Apache-2.0
// Gallery fixtures share the host controller and input helpers from test_ui.c.
#pragma once
#include "../../components/app_link/include/app_link.h"
#include "music_resume.h"

static unsigned audio_requests,played_ms,photo_requests;
static bool no_audio_info, photo_ready;
static unsigned asset_generation;
unsigned port_position(unsigned token)
{
    assert(token);
    return played_ms;
}
unsigned port_local_song_ms(int track) { assert(track>=0); return 10000; }
bool port_music_asset(unsigned clip,char asset[33])
{
    snprintf(asset,33,"%016x%016x",asset_generation,clip);
    return true;
}
bool port_audio(unsigned clip,app_link_audio_t *out)
{
    assert(clip);
    audio_requests++;
    if (no_audio_info) return false;
    port_music_asset(clip,out->asset);
    snprintf(out->title,sizeof out->title,"歌曲第 %u 首",clip);
    snprintf(out->format,sizeof out->format,"MP3");
    snprintf(out->text,sizeof out->text,"雨天的问候 %u",clip);
    out->ms=25000;
    for (unsigned i=0;i<48;i++) out->peaks[i]=i%2 ? 235 : 25;
    return true;
}
const uint16_t *port_photo(unsigned clip)
{
    static uint16_t pixels[WIDTH*HEIGHT];
    photo_requests++;
    if (!photo_ready) return NULL;
    for (unsigned i=0;i<WIDTH*HEIGHT;i++) pixels[i]=(uint16_t)clip;
    return pixels;
}
static uint16_t point(int x,int y)
{
    uint16_t p;
    esp_gsp_canvas_surface_t tile={.pixels=&p,.stride_bytes=2,.x=x,.y=y,
        .width=1,.height=1,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    draw_fn(&tile,ctx);
    return p;
}
static void check_rows(void)
{
    uint16_t background=point(240,0);
    for (int i=0;i<4;i++) {
        int y=69+i*116;
        assert(point(240,y)!=background);
        assert(point(455,y)==point(24,y));
        assert(point(240,y+55)==background);
    }
}

static bool missing_thumb;
static unsigned recordings;
unsigned port_messages(void) { return recordings; }
static unsigned catalog_revision, catalog_start=101, snapshots, audio_shift;
unsigned port_gallery_revision(void) { return catalog_revision; }
static unsigned photo_count, preloads[16], preload_count, requested_tiles;
void port_preload(unsigned clip)
{
    assert(clip>0 && clip<0x60000000);
    preloads[preload_count++%16]=clip;
}
unsigned port_item(unsigned kind,unsigned current,int delta)
{
    if (kind!=VIDEO) {
        if (!audio_count && kind!=PHOTO) return 0;
        unsigned base=kind*1000+1;
        unsigned count=kind==PHOTO ? photo_count : audio_count;
        return !current || !count ? base : base+(current-base+count+delta)%count;
    }
    if (!movies) return 0;
    if (!delta) return 101;
    assert(current>=101 && current<=103);
    return 101+(current-101+movies+delta)%movies;
}
unsigned port_items(unsigned kind,unsigned *ids,unsigned capacity)
{
    if (kind!=VIDEO) {
        unsigned count=kind==PHOTO ? photo_count : audio_count;
        assert(capacity>=count);
        for (unsigned i=0;i<count;i++) ids[i]=kind*1000+1+i+(kind==PHOTO ? 0 : audio_shift);
        return count;
    }
    assert(capacity>=movies);
    snapshots++;
    for (unsigned i=0;i<movies;i++) ids[i]=catalog_start+i;
    return movies;
}
const uint16_t *port_thumbnail(unsigned clip)
{
    static uint16_t thumb[224*224];
    assert(clip<0x60000000);
    assert((clip>=catalog_start && clip<catalog_start+movies) || clip>=3001);
    requested_tiles++;
    if (missing_thumb) return NULL;
    for (unsigned i=0;i<224*224;i++) thumb[i]=(uint16_t)clip;
    return thumb;
}

static void compare_sliding_rows(void)
{
    static uint16_t whole[WIDTH*HEIGHT],strip[HEIGHT*8];
    esp_gsp_canvas_surface_t tile={.pixels=whole,.stride_bytes=2*WIDTH,.x=0,.y=0,
        .width=WIDTH,.height=HEIGHT,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    draw_fn(&tile,ctx);
    // A clipped partial-width redraw must match the contiguous-row path.
    tile.pixels=strip; tile.stride_bytes=16; tile.x=180; tile.y=40;
    tile.width=7; tile.height=HEIGHT-40;
    draw_fn(&tile,ctx);
    for (int i=0;i<tile.height;i++) {
        assert(!memcmp(strip+i*8,whole+(tile.y+i)*WIDTH+tile.x,14));
        assert(!strip[i*8+7]);
    }
}

static void sideways(int start,int finish)
{
    down(start,168);
    down(finish,168);
    up(finish,168);
    tick(240);
}

static void test_gallery(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    movies=0;
    tick(1); tap(90,90); tick(350);
    assert(state.screen==GALLERY && !visible[GSP_TOY_BIND_HOUSE]);
    movies=7;
    missing_thumb=true;
    tick(500);
    assert(line(170)!=101);
    missing_thumb=false;
    tick(500);
    assert(line(170)==101 && line(362)==103);
    drag(170,330); tick(320);
    assert(line(170)==101);
    assert(line(32)==101 && line(460)==103);
    assert(line(6)!=line(0) && line(10)==line(0));
    down(240,350); down(240,116); tick(20);
    // The finger directly controls the offset before release.
    assert(line(170)==103 && line(362)==105);
    compare_sliding_rows();
    uint16_t header=line(6);
    up(240,116); tick(45);
    assert(line(6)==header);
    tap(128,174);
    assert(state.screen==GALLERY);
    down(128,174); tick(300); up(128,174);
    assert(state.screen==GALLERY);
    assert(line(170)==105 && line(362)==107);
    tap(352,362); tap(240,210);
    assert(state.screen==GALLERY);
    down(240,130); down(240,364); tick(40);
    assert(line(170)==103 && line(362)==105);
    compare_sliding_rows();
    up(240,364);
    tick(250);
    assert(line(170)==101);
    tap(352,362);
    assert(state.fx==PLAY && state.clip==104);
    tick(350); tap(50,48); tick(350); sideways(10,240);
    assert(state.screen==HOUSE);
    tap(90,90); tick(350);
    // Dragging from the leading edge previews the home screen under the gallery.
    down(9,210); down(45,215); tick(30);
    assert(pos[MOVIE]==36 && pos[HOUSE]==36-WIDTH);
    up(45,215); tick(300);
    assert(state.screen==GALLERY && !visible[GSP_TOY_BIND_HOME] && !pos[MOVIE]);
    down(12,170); down(212,175); tick(20);
    assert(pos[MOVIE]==200 && visible[GSP_TOY_BIND_HOME]);
    up(212,175);
    assert(pos[MOVIE]==200);
    tick(350);
    assert(state.screen==HOUSE);
    tap(90,90); tick(350);
    tap(45,45); // The top-left corner is usable media now.
    assert(state.screen==MOVIE && state.clip==101);
    tick(350); tap(50,48); tick(350); sideways(10,240);
    assert(state.screen==HOUSE);
    tap(90,90); tick(350); input=(input_t){.action=WAKE}; tick(10); tick(350); done();
    assert(state.screen==GALLERY);
    input=(input_t){.action=VIDEO,.clip=103}; tick(10);
    assert(state.screen==MOVIE && state.fx==PLAY && state.clip==103 && !state.prompt);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    fail_spare=true;
    buffers=0;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(91,97); tick(350);
    sideways(320,120);
    assert(state.screen==GALLERY && line(170)!=101);
    sideways(120,320);
    assert(line(170)==101);
    drag(365,117);
    assert(line(170)==105 && line(362)==107);
    tap(128,174);
    assert(state.fx==PLAY && state.clip==105);
    movies=3;
    fail_spare=false;
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_gallery_updates(void)
{
    app_hello_handle_t ui=NULL;
    movies=9;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(90,90); tick(350);
    unsigned before=snapshots;
    tick(500);
    assert(line(170)==101 && before==snapshots);

    drag(350,100); tick(110);
    catalog_start=201;
    catalog_revision++;
    tick(70);
    assert(snapshots==before);
    tick(80); tick(300);
    assert(line(170)==205 && line(362)==207 && snapshots==before+1);

    // Eviction during a press cannot silently select the replacement.
    down(128,174);
    catalog_start=301;
    catalog_revision++;
    movies=3;
    tick(400);
    assert(line(170)==205);
    up(128,174);
    assert(state.screen==GALLERY);
    tick(300);
    assert(line(170)==301 && line(362)==303);

    movies=0;
    catalog_revision++;
    tick(300);
    tap(128,174);
    assert(state.screen==GALLERY && line(170)!=301);
    movies=3;
    catalog_start=101;
    tick(300);
    assert(line(170)==101);
    tap(128,174);
    assert(state.screen==MOVIE && state.clip==101);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_local_song_tail(void)
{
    music_history_t history={0};
    toy_t song={.screen=SONG,.fx=PLAY,.token=1};
    toy_t home={.screen=HOUSE,.fx=STOP,.token=2};
    song=music_transition(&history,home,MUSIC,song);
    played_ms=9975;
    music_transition(&history,song,HOME,home);
    song=music_transition(&history,home,MUSIC,song);
    assert(song.start_ms==9975);
    // Last samples submitted, but still draining before FINISHED.
    played_ms=10000;
    music_transition(&history,song,HOME,home);
    song=music_transition(&history,home,MUSIC,song);
    assert(!song.start_ms && !history.count);
    played_ms=0;
}

static void test_interrupted_music(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(30); tap(360,84); tick(320);
    drag(350,110); tick(310);
    no_audio_info=true; // Waveform/title lookup contended during selection.
    tap(110,68); no_audio_info=false; tick(300);
    assert(state.clip==3005 && state.fx==PLAY && !state.start_ms);
    unsigned first=state.token;
    played_ms=12275; tick(350);
    tap(270,70); tick(250);
    assert(state.fx==HOLD);
    uint16_t played=point(240,89), glyph=point(61,68);
    sideways(10,230);
    tap(370,340); tick(350);
    assert(state.screen==REC);
    played_ms=0;
    tap(60,60); tick(350);
    tap(335,75); tick(340);
    assert(point(240,89)==played && point(61,68)==glyph);
    no_audio_info=true;
    tap(276,69); no_audio_info=false; tick(260);
    assert(state.clip==3005 && state.fx==PLAY && state.start_ms==12275);
    assert(point(240,89)==played);
    input=(input_t){FINISHED,first,0}; tick(25);
    assert(state.clip==3005 && state.start_ms==12275);
    played_ms=14500; tick(350);
    sideways(12,230); tap(240,240); tick(300);
    assert(toy_page(state)==ASK);
    input=(input_t){HOME,0,0}; tick(25); tick(350);
    tap(360,84); tick(325); tap(130,62); tick(260);
    assert(state.clip==3005 && state.start_ms==14500);
    // Completed tracks must start from zero, including replay of the final song.
    done(); tick(300); tap(220,65); tick(300);
    assert(state.clip==3005 && state.fx==PLAY && !state.start_ms);
    played_ms=3500; tick(310);
    drag(120,345); tick(300);
    tap(210,65); tick(300);
    assert(state.clip==3001 && !state.start_ms);
    played_ms=7150; tick(300);
    tap(120,183); tick(280);
    assert(state.clip==3002 && !state.start_ms);
    tap(120,65); tick(280);
    assert(state.clip==3001 && state.start_ms==7150);
    done(); tick(260);
    assert(state.clip==3002 && !state.start_ms); // automatic next always starts fresh
    played_ms=8500;
    input=(input_t){FAILED,state.token,0}; tick(40); tick(310);
    assert(state.screen==NOTICE);
    done(); tick(320);
    tap(365,96); tick(300); tap(130,190); tick(300);
    assert(state.clip==3002 && state.start_ms==8500);
    sideways(12,230);
    tap(375,350); tick(350); tap(60,60); tick(350);
    ++asset_generation; ++catalog_revision;
    tap(350,70); tick(320); tap(130,182); tick(260);
    assert(state.clip==3002 && !state.start_ms);
    played_ms=0;
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_background_completion(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(20); tap(355,86); tick(300);
    tap(105,70); tick(270);
    assert(state.clip==3001 && state.fx==PLAY);
    sideways(355,88);
    assert(line(170)==23001);
    down(240,350); down(240,116); tick(20);
    assert(line(170)==23003);
    done(); // Background music advances while the finger holds the photos.
    assert(state.clip==3002 && state.fx==PLAY && line(170)==23003);
    up(240,116); tick(300);
    assert(line(170)==23005);
    photo_ready=true;
    tap(120,135); tick(300);
    assert(toy_page(state)==MOVIE && state.photo_clip==23005 && line(170)==23005);
    tap(240,240); tick(220); tap(55,45); tick(310);
    assert(line(170)==23005 && toy_page(state)==GALLERY);
    down(9,170); down(191,170); tick(20);
    done(); // The home preview must retain its interactive offset, too.
    assert(pos[MOVIE]==182 && state.clip==3003);
    up(191,170);
    assert(pos[MOVIE]==182);
    tick(300);
    assert(toy_page(state)==HOUSE && state.clip==3003);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_cloud_gallery(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    movies=10;
    photo_count=6;
    audio_count=5;
    preload_count=requested_tiles=0;
    tick(1); tap(90,90); tick(350);
    assert(line(170)==101 && requested_tiles==4);
    assert(preload_count==4 && preloads[0]==105 && preloads[3]==108);
    tick(500);
    assert(requested_tiles==4 && preload_count==4);
    // Cancel a partial drag. Crossing the threshold and returning is not a tap.
    down(240,350); down(240,100); down(240,318); up(240,318); tick(300);
    assert(line(170)==101 && state.screen==GALLERY);
    assert(requested_tiles==8);
    drag(350,170); tick(260);
    assert(line(170)==105 && requested_tiles==8); // Reuse cancelled page.
    drag(140,310); tick(260);
    assert(line(170)==101 && requested_tiles==8); // Reuse previous page.
    preload_count=4;
    drag(350,170); tick(260);
    assert(line(170)==105 && requested_tiles==8);
    assert(preload_count==10 && preloads[4]==109 && preloads[5]==110);
    down(320,54); down(80,54); tick(20);
    assert(line(170)==106); // Finger-tracked horizontal translation.
    compare_sliding_rows();
    down(287,54); up(287,54); tick(250);
    assert(line(170)==105 && state.screen==GALLERY);
    sideways(360,90);
    check_rows(); assert(!visible[GSP_TOY_BIND_HOUSE]);
    sideways(360,90);
    // No media control or timeout may cover a completed still.
    assert(line(170)==23001 && line(362)==23003);
    tap(128,174);
    assert(state.screen==MOVIE && state.fx==PLAY && state.clip==23001 && !state.prompt);
    frame=500;
    done(); tick(250);
    assert(line(140)==640);
    assert(!visible[GSP_TOY_BIND_PLAY] && !visible[GSP_TOY_BIND_PAUSE]);
    tick(14000);
    assert(state.screen==MOVIE && line(140)==640);
    drag(340,114);
    assert(state.clip==23002 && state.fx==PLAY);
    frame=3000;
    tick(40); done(); tick(300);
    assert(line(140)==3140);
    tap(240,240);
    assert(visible[GSP_TOY_BIND_HOUSE] && !visible[GSP_TOY_BIND_PAUSE]);
    tick(250); tap(50,60); tick(300);
    assert(state.screen==GALLERY && line(170)==23001);
    sideways(10,260);
    assert(state.screen==HOUSE);
    tap(350,80); tick(300);
    assert(state.screen==GALLERY);
    check_rows();
    unsigned before=requested_tiles;
    tap(350,59); tick(260);
    assert(state.screen==SONG && state.fx==PLAY && state.clip==3001 && !state.prompt);
    assert(toy_page(state)==GALLERY && !visible[GSP_TOY_BIND_PAUSE]);
    uint16_t bar=point(226,89);
    played_ms=12000; tick(350);
    assert(point(226,89)!=bar);
    tap(65,68); tick(300);
    assert(state.fx==HOLD && state.paused);
    tap(229,68); tick(300);
    assert(state.fx==CONTINUE && !state.paused);
    unsigned token=state.token;
    drag(360,130); tick(260);
    assert(state.clip==3001 && state.token==token && requested_tiles==before);
    tap(145,62); tick(260);
    assert(state.clip==3005 && state.fx==PLAY);
    done(); tick(13000);
    assert(toy_page(state)==GALLERY); // Last song does not wrap or time out.
    drag(120,350); tick(260);
    tap(65,68); tick(250);
    assert(state.clip==3001 && state.fx==PLAY);
    sideways(10,260);
    assert(toy_page(state)==HOUSE && state.clip==3001 && state.fx==IDLE);
    done(); tick(300);
    assert(state.clip==3002 && toy_page(state)==HOUSE && state.fx==PLAY);
    tap(350,80); tick(280);
    assert(toy_page(state)==GALLERY && state.clip==3002);
    sideways(350,80);
    assert(line(170)==23001);
    photo_ready=false; photo_requests=0;
    tap(128,174); tick(260);
    assert(toy_page(state)==MOVIE && state.clip==3002 && state.fx==IDLE && photo_requests);
    photo_ready=true; tick(100);
    assert(line(130)==23001);
    drag(360,110); tick(100); tick(300);
    assert(state.clip==3002 && line(130)==23002);
    tap(240,240); tick(200); tap(62,61); tick(300);
    assert(toy_page(state)==GALLERY && line(170)==23001 && state.clip==3002);
    sideways(350,80); check_rows();
    tap(128,172); tick(300);
    assert(state.screen==MESSAGES && state.fx==PLAY && state.clip==4002);
    tap(62,179); tick(300);
    assert(state.paused && state.clip==4002);
    tap(62,179); tick(300);
    unsigned same=state.token;
    done(); tick(300);
    assert(state.token==same && state.clip==4002 && toy_page(state)==GALLERY);
    tap(62,179); tick(300);
    assert(state.fx==PLAY && state.clip==4002 && state.token!=same);
    sideways(10,230);
    input=(input_t){.action=WAKE}; tick(320);
    assert(state.fx==SAY && state.screen==ASK);
    played_ms=0;
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    test_local_song_tail();
    test_interrupted_music();
    test_background_completion();
    movies=3;
    photo_count=audio_count=0;
}

static void test_recording_list(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); sideways(380,95); tick(300);
    assert(state.screen==GALLERY && state.fx==STOP);
    tap(120,60); tick(260);
    assert(state.screen==GALLERY);
    sideways(12,240);
    assert(state.screen==HOUSE);
    recordings=6;
    preload_count=requested_tiles=audio_requests=0;
    no_audio_info=true;
    tap(441,241); tick(300);
    assert(state.screen==GALLERY && !requested_tiles && !preload_count);
    assert(audio_requests==4);
    check_rows();
    no_audio_info=false; tick(400);
    assert(audio_requests==8);
    drag(350,110); tick(260);
    tap(352,166); tick(280);
    assert(state.screen==MESSAGES && state.fx==PLAY && state.clip==0x80000001u && !state.prompt);
    drag(130,350); tick(260);
    tap(60,60); tick(280);
    assert(state.clip==0x80000006u);
    sideways(10,230);
    recordings=2;
    audio_count=5;
    preload_count=requested_tiles=0;
    tap(441,241); tick(300);
    check_rows();
    assert(!requested_tiles && !preload_count);
    down(120,60);
    recordings=3; // Flash indexing completed under the finger.
    up(120,60); tick(400);
    assert(toy_page(state)==GALLERY);
    tap(120,60); tick(280);
    assert(state.screen==MESSAGES && state.clip==0x80000003u);
    input=(input_t){.action=PREV}; tick(300);
    assert(state.clip==4005);
    input=(input_t){.action=NEXT}; tick(300);
    assert(state.clip==0x80000003u);
    tap(238,402); tick(300);
    assert(state.clip==4001);
    sideways(10,230);
    recordings=1024;
    audio_count=0;
    tap(441,241); tick(280);
    tap(120,60); tick(280);
    assert(state.clip==0x80000400u);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    recordings=0;
}

// Exercise the actual pointer observer, including the same hit test the
// controller performs on release. A whole row represents one transport.
static void audio_tap(int x,int y,unsigned clip,effect_t effect)
{
    int before=effects;
    tap(x,y);
    assert(effects==before+1 && state.clip==clip && state.fx==effect);
    assert(toy_page(state)==GALLERY);
    tick(160);
}

static void test_audio_targets(bool voice)
{
    app_hello_handle_t ui=NULL;
    recordings=voice ? 2 : 0;
    audio_count=7;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(40); tap(voice ? 440 : 365,voice ? 240 : 104); tick(310);
    for (unsigned i=0;i<4;i++) {
        int top=16+116*(int)i;
        unsigned clip=voice ? (i<2 ? RECORDING_BASE+2-i : 4001+i-2) : 3001+i;
        audio_tap(155,top+32,clip,PLAY);      // Title or transcript
        unsigned token=state.token;
        audio_tap(424,top+32,clip,HOLD);      // Duration
        audio_tap(257,top+73,clip,CONTINUE);  // Waveform or progress
        audio_tap(17,top+54,clip,HOLD);       // Background at the gesture edge
        audio_tap(465,top+54,clip,CONTINUE);  // Trailing background
        audio_tap(137,top+75,clip,HOLD);      // Format or waveform
        audio_tap(63,top+54,clip,CONTINUE);   // Icon
        assert(state.token==token);
    }
    int before=effects;
    tap(238,7); // Indicator
    for (int i=0;i<3;i++) {
        int gap=124+i*116;
        for (int y=gap;y<gap+8;y++) tap(264,y);
        down(260,gap-3); up(260,gap+10); // Finger drifts onto the next row.
        down(260,gap+3); up(260,gap+12);
    }
    down(410,170); down(390,170); up(410,170); tick(270);
    drag(350,110); tick(260);
    drag(110,350); tick(260);
    sideways(18,55); // Cancel a return gesture that began on a playable row.
    assert(effects==before);
    // A contact that starts during snap-back must stay ignored until release,
    // even if the touch driver repeats its pressed sample after the animation.
    down(18,180); down(55,180); up(55,180);
    down(423,166); tick(150); down(423,166); up(423,166);
    assert(effects==before);
    // A background cache change can advance the directory revision without
    // replacing this item. It must still pause when the finger lifts.
    unsigned previous=state.clip;
    down(246,437); catalog_revision++; up(246,437);
    assert(state.clip==previous && state.fx==HOLD && effects==before+1);
    tick(400);
    catalog_revision++;
    audio_tap(430,394,previous,CONTINUE);
    before=effects;
    down(147,393); audio_shift=20; catalog_revision++; up(147,393);
    assert(effects==before); // Same slot, different target.
    audio_shift=0; catalog_revision++; tick(400);
    down(247,437); audio_count=1; catalog_revision++; up(247,437);
    assert(effects==before); // The fourth card disappeared under the finger.
    tick(400);
    tap(245,430);
    assert(effects==before);
    sideways(18,254);
    assert(toy_page(state)==HOUSE && state.clip==previous && !state.paused);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    recordings=audio_count=0;
}

static void test_audio_corners(void)
{
    app_hello_handle_t ui=NULL;
    audio_count=4;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(40); tap(365,104); tick(310);
    int before=effects;
    for (int x=13;x<=466;x+=453) {
        tap(x,133); tap(x,238);
        tap(x,249); tap(x,354);
        tick(160);
    }
    assert(effects==before);
    audio_tap(13,186,3002,PLAY);
    audio_tap(466,186,3002,HOLD);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    audio_count=0;
}
