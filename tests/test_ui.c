// Host-side controller integration. No display, timing or firmware dependencies.
#include "app_hello.h"
#include "bundle_gsp.h"
#include "port.h"
#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static unsigned now, movies=3, audio_count;
static input_t input;
static toy_t state;
static uint16_t frame;
static uint16_t *back;
static bool fail_spare;
static unsigned buffers;
static unsigned level, index_shown, fetches, invalidations, requested;
static bool clear_old_thinking;
static bool preparing, thinking, missing_bear, fail_canvas;
static uint16_t bear_pixels[HEIGHT*WIDTH];
static draw_cb_t bear_draw;
const uint16_t *port_bear(unsigned index)
{
    assert(index<48);
    requested=index;
    fetches++;
    if (missing_bear) return NULL; // The last successfully acquired frame remains valid.
    index_shown=index;
    bear_pixels[WIDTH*120+190]=(uint16_t)(index+100);
    return bear_pixels;
}
unsigned port_voice_level(void) { return level; }
bool port_thinking(void) { return thinking; }
bool port_preparing_reply(void) { return preparing; }

static int effects;
static void *ctx;
static void (*timer_fn)(esp_gsp_handle_t,void *);
static void (*touch_fn)(esp_gsp_handle_t,int32_t,int32_t,bool,void *);
static void (*draw_fn)(const esp_gsp_canvas_surface_t *,void *);

bool port_init(void) { return true; }
void port_close(void) { free(back); back=NULL; }
unsigned port_now(void) { return now; }
int port_tracks(screen_t screen) { return screen==MOVIE ? 0 : 2; }
void *port_pixels(void)
{
    if (buffers++ && fail_spare) return NULL;
    return calloc(WIDTH*HEIGHT,sizeof(uint16_t));
}
bool port_frame(uint16_t **buffer)
{
    uint16_t *pixels=*buffer;
    if (!frame) return false;
    if (back) {
        assert(pixels && pixels!=back);
        *buffer=back;
        back=pixels;
        pixels=*buffer;
    }
    for (int y=0;y<HEIGHT;y++)
        for (int x=0;x<WIDTH;x++) pixels[y*WIDTH+x]=frame+y;
    frame=0;
    return true;
}
bool port_effect(toy_t s)
{
    effects++;
    state=s;
    if (clear_old_thinking) {
        clear_old_thinking=false;
        thinking=false;
    }
    return true;
}
input_t port_input(void) { input_t event=input; input=(input_t){0}; return event; }
static void tick(unsigned ms) { now+=ms; timer_fn(ctx,ctx); }
static void done(void) { input=(input_t){FINISHED,state.token,0}; tick(1); }
static void down(int x,int y) { touch_fn(ctx,x,y,true,ctx); }
static void up(int x,int y) { touch_fn(ctx,x,y,false,ctx); }
static void tap(int x,int y) { down(x,y); up(x,y); }
static void drag(int y1,int y2) { down(240,y1); down(240,y2); up(240,y2); }
static uint16_t line(int y)
{
    uint16_t pixels[8]={0};
    esp_gsp_canvas_surface_t region={.pixels=pixels,.stride_bytes=8,.x=181,.y=y,
        .width=3,.height=1,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    draw_fn(&region,ctx);
    assert(pixels[0]==pixels[2] && !pixels[3]);
    return pixels[0];
}
#include "ui_stub/gallery_checks.h"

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

static app_hello_handle_t open_movie(void)
{
    app_hello_handle_t ui=NULL;
    buffers=0;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1);
    tap(80,80);
    assert(state.screen==GALLERY && state.fx==STOP && !state.clip);
    tick(100);
    assert(visible[GSP_TOY_BIND_HOME] && visible[GSP_TOY_BIND_MOVIE]);
    assert(pos[HOUSE]<0 && pos[MOVIE]>0 && pos[MOVIE]-pos[HOUSE]==WIDTH);
    tick(260);
    assert(!visible[GSP_TOY_BIND_HOME] && !pos[MOVIE]);
    assert(line(170)==101);
    uint16_t rim=line(15);
    tap(128,174);
    assert(line(15)!=rim);
    assert(state.fx==PLAY && state.clip==101 && line(120)!=0);
    frame=1000;
    tick(50); tick(350);
    assert(line(120)==1120);
    uint16_t full[3*WIDTH]={0};
    esp_gsp_canvas_surface_t tile={.pixels=full,.stride_bytes=2*WIDTH,.x=0,.y=118,
        .width=WIDTH,.height=3,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    draw_fn(&tile,ctx);
    for (int i=0;i<3*WIDTH;i++) assert(full[i]==1118+i/WIDTH);
    return ui;
}
static void test_swipes(void)
{
    app_hello_handle_t ui=open_movie();
    int before=effects;
    down(1,1); down(80,200); up(80,200);
    assert(effects==before);
    down(240,240); up(241,245);
    assert(state.fx==HOLD);
    tap(235,240);
    assert(state.fx==HOLD);
    tick(300);
    tap(230,240);
    assert(state.fx==CONTINUE);
    tick(1800);
    before=effects;
    down(240,240); down(260,195); tick(50);
    assert(line(150)>1150 && line(479)==(((uint16_t)1435&0xf7de)>>1)+0x1083);
    up(260,195); tick(300);
    assert(effects==before && line(150)==1150);
    down(130,240); down(340,230); up(240,242); tick(300);
    assert(effects==before);
    drag(300,120);
    assert(state.screen==MOVIE && state.fx==PLAY && state.clip==102 && !state.prompt);
    unsigned second=state.token;
    uint16_t at_release=line(15);
    tick(75);
    assert(line(15)>at_release); // Keep moving while the next stream is opening.
    tick(325);
    assert(line(15)>=1000 && line(479)!=0);
    input=(input_t){FINISHED,second-1,0};
    tick(10);
    assert(state.token==second && !state.paused);
    frame=2000;
    tick(10); tick(75);
    assert(line(0)>=1000 && line(0)<1480 && line(479)>=2000);
    tick(280);
    assert(line(11)==2011);
    drag(130,331);
    assert(state.clip==101 && state.fx==PLAY);
    frame=3000;
    tick(60); tick(70);
    assert(line(0)>=3000 && line(479)>=2000 && line(479)<2480);
    tick(330);
    assert(line(479)==3479 && !visible[GSP_TOY_BIND_PAUSE]);
    tap(400,390);
    assert(visible[GSP_TOY_BIND_PAUSE] && visible[GSP_TOY_BIND_HOUSE]);
    tick(2000);
    assert(!visible[GSP_TOY_BIND_PAUSE] && !visible[GSP_TOY_BIND_HOUSE]);
    tap(240,240); tick(400);
    assert(state.fx==HOLD && visible[GSP_TOY_BIND_PLAY]);
    tap(399,383); tick(400);
    assert(state.fx==HOLD);
    tap(240,240); tick(400);
    assert(state.fx==CONTINUE && visible[GSP_TOY_BIND_PAUSE]);
    movies=1;
    drag(300,60); tick(400);
    assert(state.fx==CONTINUE && line(23)==3023);
    movies=3;
    drag(170,400);
    assert(state.fx==PLAY && state.clip==103);
    tick(100);
    tap(56,54);
    assert(state.screen==GALLERY && state.fx==STOP && line(170)==101);
    sideways(10,230);
    assert(state.screen==HOUSE && state.fx==STOP);
    tick(250);
    assert(visible[GSP_TOY_BIND_HOME] && !visible[GSP_TOY_BIND_MOVIE]);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}
static void test_voice_interruptions(void)
{
    app_hello_handle_t ui=open_movie();
    input=(input_t){.action=WAKE};
    tick(330);
    assert(state.fx==PLAY && state.clip==101 && !visible[GSP_TOY_BIND_QUESTION]);
    input=(input_t){.action=HOME}; tick(10); tick(300);
    tap(240,240); tick(310); done();
    assert(state.screen==ASK && state.mic==COMMAND);
    input=(input_t){.action=RECORD};
    tick(10);
    assert(state.screen==REC && state.fx==STOP && !state.prompt && state.mic==MUTE);
    drag(360,150);
    tick(400);
    assert(!visible[GSP_TOY_BIND_FINISH] && !visible[GSP_TOY_BIND_RED]);
    tap(56,56); tick(330);
    assert(state.screen==ASK && state.fx==SAY);
    done();
    input=(input_t){.action=RECORD}; tick(10); tick(300);
    tap(240,221);
    input=(input_t){.action=WAKE}; tick(10);
    assert(state.mic==RECORDING && state.fx==CAPTURE && visible[GSP_TOY_BIND_FINISH]);
    tap(240,390);
    assert(state.mic==RECORDING);
    tick(780);
    tap(240,390);
    assert(state.mic==MUTE && state.fx==COMMIT);
    input=(input_t){.action=SAVED,.token=state.token};
    tick(5);
    assert(state.screen==MESSAGES && state.fx==SAY && !strcmp(state.prompt,"replay"));
    tick(240); done();
    assert(state.mic==PASSIVE && state.fx==PLAY);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_home_during_voice_change(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(242,239); tick(560); done();
    assert(state.screen==ASK && state.mic==COMMAND);
    tap(354,381); // Old video icon now reawakens the bear.
    assert(state.screen==ASK && state.fx==SAY);
    tick(500);
    down(56,56);
    tick(50); done(); // Prompt completes during the 88 ms press.
    assert(state.mic==COMMAND);
    tick(37); up(56,56);
    assert(state.fx==STOP && state.screen==HOUSE);
    tick(300);
    assert(visible[GSP_TOY_BIND_HOME] && !visible[GSP_TOY_BIND_QUESTION]);
    tap(240,240); tick(550); done();
    input=(input_t){.action=LISTEN,.clip=0x60000012};
    tick(80);
    assert(state.screen==MESSAGES && state.fx==PLAY);
    down(46,48);
    done(); // A spoken reply handed the same visible page back to the mic.
    up(48,54);
    assert(state.screen==HOUSE && state.fx==STOP);
    tick(400); tap(240,240); tick(400);
    down(55,55); down(55,90);
    done();
    down(55,57); up(55,57);
    assert(state.screen==ASK && state.mic==COMMAND);
    tap(55,55);
    assert(state.screen==HOUSE && state.fx==STOP);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

#include "ui_stub/voice_checks.h"
#include "ui_stub/caption_checks.h"
#include "ui_stub/lab_checks.h"
#include "ui_stub/settings_checks.h"
#include "ui_stub/adventure_checks.h"

static void test_home_from_media_wake(void)
{
    app_hello_handle_t ui=open_movie();
    input=(input_t){.action=WAKE}; tick(300);
    assert(state.fx==PLAY && state.clip==101);
    tap(240,240); tick(300);
    tap(53,51); tick(300);
    assert(state.screen==GALLERY);
    input=(input_t){.action=WAKE}; tick(310);
    assert(state.screen==GALLERY);
    sideways(10,220);
    input=(input_t){.action=WAKE}; tick(20); tick(300);
    assert(state.screen==ASK);
    done();
    input=(input_t){.action=WAKE}; tick(10);
    assert(state.mic==COMMAND);
    tap(51,51);
    assert(state.screen==HOUSE && state.fx==STOP);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_no_video(void)
{
    movies=0;
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(80,80);
    assert(state.screen==GALLERY && state.fx==STOP);
    tick(300); tap(128,174);
    assert(state.screen==GALLERY);
    input=(input_t){.action=VIDEO};
    tick(1);
    assert(state.screen==NOTICE && !strcmp(state.prompt,"missing"));
    tick(300);
    assert(visible[GSP_TOY_BIND_QUESTION] && index_shown<8);
    done();
    assert(state.screen==HOUSE && state.fx==STOP);
    tick(300);
    assert(visible[GSP_TOY_BIND_HOME] && !visible[GSP_TOY_BIND_QUESTION]);
    movies=3;
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void check_bear_frame(void)
{
    uint16_t pixels[8]={0};
    esp_gsp_canvas_surface_t region={.pixels=pixels,.stride_bytes=8,.x=190,.y=119,
        .width=2,.height=2,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    assert(bear_draw);
    bear_draw(&region,ctx);
    assert(!pixels[0] && !pixels[2] && pixels[4]==index_shown+100 && !pixels[6]);
}

static void expect_transition(int first,int direction,unsigned end)
{
    for (int i=0;i<8;i++) {
        unsigned index=(unsigned)(first+direction*i);
        assert(index_shown==index);
        unsigned before=fetches;
        tick(20);
        assert(fetches==before && index_shown==index);
        tick(20);
    }
    assert(index_shown==end);
}

static void test_bear(void)
{
    unsigned before_wake=fetches;
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1);
    assert(fetches==before_wake+1 && requested==0);
    tick(60);
    assert(fetches==before_wake+1); // Do not refetch every idle tick.
    down(240,240);
    tick(510);
    assert(state.screen==ASK && state.fx==SAY);
    int effects_before=effects;
    tick(300);
    down(240,240); tick(500); up(240,240);
    assert(effects==effects_before && index_shown==0);
    assert(!visible[GSP_TOY_BIND_HOUSE] && visible[GSP_TOY_BIND_QUESTION]);
    assert(!visible[GSP_TOY_BIND_BACKUP] && !visible[GSP_TOY_BIND_EARS]);
    check_bear_frame();
    unsigned old=fetches, redraws=invalidations;
    tick(90); tick(120);
    assert(fetches==old && invalidations==redraws);
    level=3;
    tick(40);
    assert(index_shown==2); // Quiet playback still opens the mouth.
    // The configured Doubao voice spends much of a phrase between 30 and
    // 80. Keep distinct shapes through this range instead of clipping early.
    level=35;
    tick(40); assert(index_shown==3);
    level=66;
    tick(40); assert(index_shown==4);
    level=130;
    tick(40);
    assert(index_shown==5);
    for (int i=0;i<42;i++) {
        tick(40);
        assert(index_shown==5); // Do not blink through a loud syllable.
    }
    level=0;
    tick(40);
    assert(index_shown>=3 && index_shown<5);
    tick(40); tick(40);
    assert(index_shown==0);
    level=100;
    tick(40);
    assert(index_shown>0 && index_shown<=2);
    tick(40); tick(40);
    assert(index_shown==5);
    level=0;
    tick(40); tick(40); tick(40);
    assert(index_shown==0);
    thinking=true;
    clear_old_thinking=true;
    done();
    assert(state.mic==COMMAND && !thinking);
    expect_transition(24,1,8);
    level=100;
    for (int i=0;i<18;i++) tick(40);
    assert(index_shown>8 && index_shown<=15);
    for (int i=0;i<35;i++) tick(40);
    assert(index_shown==16);
    tick(60); assert(index_shown==17);
    tick(60); assert(index_shown==16);
    tick(80); assert(index_shown==8);
    thinking=true;
    tick(40);
    expect_transition(32,1,18);
    input=(input_t){.action=LISTEN,.clip=0x60000001};
    tick(40);
    assert(state.screen==MESSAGES && state.fx==PLAY);
    expect_transition(40,1,0);
    assert(visible[GSP_TOY_BIND_QUESTION] && !visible[GSP_TOY_BIND_NOTES]);
    assert(!visible[GSP_TOY_BIND_PAUSE] && !visible[GSP_TOY_BIND_PLAY]);
    check_bear_frame();
    tick(40); assert(index_shown==2);
    level=0;
    tick(40); tick(40);
    tick(2130); assert(index_shown==6);
    tick(70); assert(index_shown==7);
    tick(70); assert(index_shown==6);
    tick(70); assert(index_shown==0);
    thinking=false;
    done();
    expect_transition(24,1,8);
    tap(385,380);
    assert(state.screen==ASK && state.fx==SAY);
    tick(320);
    tap(62,60);
    tick(260);
    assert(state.fx==STOP && visible[GSP_TOY_BIND_HOME]);
    old=fetches;
    tick(700);
    assert(fetches==old);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    level=0;
}

static void test_anticipate_speech(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(10); tap(240,240); tick(360); done();
    expect_transition(24,1,8);
    thinking=true; tick(40);
    expect_transition(32,1,18);
    preparing=true; level=80; tick(40);
    expect_transition(40,1,0);
    tick(60);
    assert(index_shown==0 && state.mic==COMMAND); // No spurious lip movement.
    thinking=preparing=false;
    input=(input_t){.action=LISTEN,.clip=0x60000001};
    tick(40);
    assert(index_shown==2 && state.fx==PLAY);
    level=0;
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_pose_handoff(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(10); tap(240,240); tick(300);
    assert(index_shown<8 && visible[GSP_TOY_BIND_QUESTION]);
    unsigned redraws=invalidations;
    missing_bear=true;
    done();
    assert(state.mic==COMMAND && !visible[GSP_TOY_BIND_EARS]);
    unsigned before=fetches;
    assert(requested==24);
    tick(20);
    assert(fetches==before+1 && requested==24);
    assert(invalidations==redraws+1 && !visible[GSP_TOY_BIND_EARS]); // Greeting caption cleared.
    check_bear_frame();
    missing_bear=false;
    tick(20);
    assert(!visible[GSP_TOY_BIND_EARS] && invalidations==redraws+2);
    expect_transition(24,1,8);
    check_bear_frame();
    missing_bear=true;
    thinking=true;
    tick(20); tick(40); tick(40); tick(19);
    assert(!visible[GSP_TOY_BIND_PONDER]);
    check_bear_frame();
    tick(1);
    assert(visible[GSP_TOY_BIND_PONDER] && !visible[GSP_TOY_BIND_EARS]);
    missing_bear=false;
    tick(40);
    assert(!visible[GSP_TOY_BIND_PONDER] && index_shown>=18);
    check_bear_frame();
    missing_bear=true;
    thinking=false;
    tick(20); tick(60);
    input=(input_t){.action=LISTEN,.clip=0x60000017};
    tick(20);
    assert(!visible[GSP_TOY_BIND_BACKUP]);
    tick(20); // A rapid second handoff must not extend the 100 ms grace period.
    assert(visible[GSP_TOY_BIND_BACKUP]);
    missing_bear=false;
    tick(40);
    assert(!visible[GSP_TOY_BIND_BACKUP] && index_shown<8);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_interrupt_motion(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(10); tap(240,240); tick(300); done();
    assert(index_shown==24);
    tick(40); tick(40); tick(40);
    assert(index_shown==27);
    input=(input_t){.action=LISTEN,.clip=0x60000011};
    tick(40);
    assert(state.fx==PLAY && index_shown==26);
    tick(40); assert(index_shown==25);
    tick(40); assert(index_shown==24);
    tick(40); assert(index_shown==0);
    done(); tick(40); tick(40); tick(40); tick(40);
    assert(index_shown==28);
    thinking=true;
    tick(40); assert(index_shown==29);
    tick(40); assert(index_shown==30);
    tick(40); assert(index_shown==31);
    tick(40); assert(index_shown==8);
    tick(40); expect_transition(32,1,18);
    thinking=false;
    tick(40); expect_transition(39,-1,8);
    input=(input_t){.action=LISTEN,.clip=0x60000012};
    tick(40); expect_transition(31,-1,0);
    done(); assert(index_shown==24);
    tick(260); assert(index_shown==25); // A delayed tick advances one frame.
    missing_bear=true;
    tick(40); assert(requested==26 && index_shown==25);
    input=(input_t){.action=LISTEN,.clip=0x60000013};
    tick(20);
    assert(state.fx==PLAY && requested==24);
    missing_bear=false;
    tick(20); assert(index_shown==24);
    tick(40); assert(index_shown==0);
    tap(240,240);
    assert(state.mic==COMMAND && index_shown==24); tick(150);
    tap(43,46);
    assert(state.screen==HOUSE && state.fx==STOP);
    unsigned before=fetches;
    tick(80); tick(360);
    assert(fetches==before && visible[GSP_TOY_BIND_HOME]);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_pose_extremes(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(240,240); tick(300);
    level=80;
    tick(40); tick(40); tick(40);
    assert(index_shown==5);
    done();
    assert(state.mic==COMMAND && index_shown==3);
    tick(20); assert(index_shown==1);
    tick(20); assert(index_shown==0);
    tick(20); expect_transition(24,1,8);
    for (int i=0;i<27;i++) tick(40);
    assert(index_shown==15);
    thinking=true;
    tick(40); assert(index_shown==13);
    tick(20); assert(index_shown==11);
    tick(20); assert(index_shown==9);
    tick(20); assert(index_shown==8);
    tick(20); expect_transition(32,1,18);
    for (int i=0;i<22;i++) tick(40);
    assert(index_shown==23);
    input=(input_t){.action=LISTEN,.clip=0x60000012};
    tick(20); assert(index_shown==21 && state.fx==PLAY);
    tick(20); assert(index_shown==19);
    tick(20); assert(index_shown==18);
    tick(20); expect_transition(40,1,0);
    level=0;
    done();
    expect_transition(47,-1,18);
    thinking=false;
    tick(20); expect_transition(39,-1,8);
    for (int i=0;i<27;i++) tick(40);
    assert(index_shown==15);
    tick(1050); // A delayed tick must not jump straight to the blink at frame 8.
    assert(index_shown==14);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_transition_recovery(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(240,240); tick(300); done();
    assert(index_shown==24);
    missing_bear=true;
    tick(40); assert(index_shown==24 && requested==25);
    missing_bear=false;
    tick(20); assert(index_shown==25);
    tick(20); assert(index_shown==26);
    missing_bear=true;
    tick(40); assert(index_shown==26 && requested==27);
    tick(80); assert(index_shown==26 && !visible[GSP_TOY_BIND_EARS]);
    thinking=true;
    tick(20); assert(visible[GSP_TOY_BIND_PONDER]);
    missing_bear=false;
    tick(20); assert(index_shown==18 && !visible[GSP_TOY_BIND_PONDER]);
    thinking=false;
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_pause_and_replay(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(10); tap(240,240); tick(300); done();
    input=(input_t){.action=LISTEN,.clip=0x60000018};
    tick(20);
    tap(240,240);
    tick(50);
    assert(state.fx==HOLD && state.mic==COMMAND && visible[GSP_TOY_BIND_QUESTION]);
    input=(input_t){.action=PAUSE};
    tick(50); tick(300);
    assert(state.fx==HOLD && state.mic==PASSIVE);
    assert(!visible[GSP_TOY_BIND_QUESTION] && visible[GSP_TOY_BIND_PLAY]);
    assert(visible[GSP_TOY_BIND_NOTES] && visible[GSP_TOY_BIND_HOUSE]);
    tap(240,240); tick(300);
    assert(state.fx==CONTINUE && visible[GSP_TOY_BIND_QUESTION]);
    done();
    assert(state.mic==COMMAND);
    input=(input_t){.action=REPEAT};
    tick(20);
    assert(state.fx==PLAY && state.clip==0x60000018);
    done();
    assert(state.fx==STOP && state.mic==PASSIVE && state.screen==HOUSE);
    tick(300);
    assert(visible[GSP_TOY_BIND_HOME] && !visible[GSP_TOY_BIND_QUESTION]);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_bear_fallback(void)
{
    missing_bear=true;
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(10); tap(240,240); tick(380);
    assert(visible[GSP_TOY_BIND_BACKUP]);
    uint16_t backdrop[3]={0};
    esp_gsp_canvas_surface_t tile={.pixels=backdrop,.stride_bytes=6,.x=4,.y=6,
        .width=2,.height=1,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    bear_draw(&tile,ctx);
    assert(backdrop[0] && backdrop[0]==backdrop[1] && !backdrop[2]);
    tile.x=WIDTH-1;
    backdrop[0]=0;
    bear_draw(&tile,ctx);
    assert(!backdrop[0]);
    done();
    assert(visible[GSP_TOY_BIND_EARS] && !visible[GSP_TOY_BIND_BACKUP]);
    thinking=true;
    tick(60);
    assert(visible[GSP_TOY_BIND_PONDER] && !visible[GSP_TOY_BIND_EARS]);
    missing_bear=false;
    thinking=false;
    tick(80);
    assert(!visible[GSP_TOY_BIND_PONDER] && !visible[GSP_TOY_BIND_EARS]);
    check_bear_frame();
    unsigned redraws=invalidations;
    missing_bear=true;
    tick(800);
    assert(!visible[GSP_TOY_BIND_EARS] && invalidations==redraws);
    missing_bear=false;
    tick(70);
    assert(invalidations>redraws);
    check_bear_frame();
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);

    fail_canvas=true;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(10); tap(240,240); tick(380);
    assert(visible[GSP_TOY_BIND_BACKUP]);
    done();
    assert(visible[GSP_TOY_BIND_EARS]);
    tap(54,54);
    assert(state.fx==STOP);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    fail_canvas=false;
}

static void test_frame_swap(bool single)
{
    fail_spare=single;
    back=calloc(WIDTH*HEIGHT,sizeof *back);
    assert(back);
    uint16_t *original=back;
    app_hello_handle_t ui=open_movie();
    assert(back!=original && line(10)==1010);
    frame=2000; tick(40);
    assert(back==original && line(40)==2040);
    drag(360,120);
    assert(state.clip==102 && line(20)>=2000);
    frame=3000; tick(40); tick(80);
    assert(back!=original && line(479)>=3000);
    if (!single) assert(line(10)>=2000 && line(10)<2480);
    frame=4000; tick(40);
    assert(back==original && line(479)>=4000);
    tick(300);
    assert(line(77)==4077);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK && !back);
    fail_spare=false;
}

static void test_single_buffer(void)
{
    fail_spare=true;
    app_hello_handle_t ui=open_movie();
    drag(300,100);
    assert(state.clip==102);
    tick(500);
    assert(line(80)>=1000);
    frame=4000;
    tick(50); tick(350);
    assert(line(420)==4420);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}
int main(void)
{
    test_adventures(); test_settings(); test_idle_power();
    test_laboratory();
    app_hello_handle_t bad=NULL;
    assert(app_hello_create(NULL,&bad)==ESP_GSP_ERR_INVALID_ARG);
    assert(app_hello_create(&bad,NULL)==ESP_GSP_ERR_INVALID_ARG);
    assert(app_hello_destroy(NULL)==ESP_GSP_ERR_INVALID_ARG);
    assert(app_hello_destroy(&bad)==ESP_GSP_ERR_INVALID_ARG);
    test_family_navigation();
    test_gallery();
    test_gallery_updates();
    test_cloud_gallery();
    test_recording_list();
    test_audio_corners();
    test_audio_targets(false);
    test_audio_targets(true);
    test_swipes();
    test_recorder_ready();
    test_voice_interruptions();
    test_home_during_voice_change();
    test_home_from_media_wake();
    test_no_video();
    test_speech_timeout();
    test_voice_tools();
    test_captions();
    test_interrupted_reply();
    test_bear();
    test_anticipate_speech();
    test_pose_handoff();
    test_interrupt_motion();
    test_pose_extremes();
    test_transition_recovery();
    test_pause_and_replay();
    test_bear_fallback();
    test_frame_swap(false);
    test_frame_swap(true);
    test_single_buffer();
    puts("Controller transitions, bear poses, voice, video swipes, frame handover and controls PASS");
    return 0;
}
bool visible[32];
int pos[7];
int esp_gsp_set_visible(void *ui,uint16_t id,bool on)
{
    (void)ui;
    // A newly visible voice layer must already be at the edge of the panel.
    if (id==GSP_TOY_BIND_QUESTION && on) assert(pos[ASK]==WIDTH);
    visible[id]=on;
    return 0;
}
int esp_gsp_set_pointer_observer(void *ui,touch_cb_t cb,void *data)
{
    (void)ui;
    if (cb) {
        memset(visible,0,sizeof visible);
        memset(pos,0,sizeof pos);
        visible[GSP_TOY_BIND_HOME]=true;
    }
    touch_fn=cb;
    ctx=data;
    return 0;
}
int esp_gsp_canvas_set_draw_cb(void *ui,uint16_t id,draw_cb_t cb,void *data)
{
    (void)ui; (void)data;
    if (id==GSP_TOY_BIND_BEAR) {
        if (fail_canvas) return ESP_GSP_ERR_NO_MEM;
        bear_draw=cb;
    } else draw_fn=cb;
    return 0;
}
int esp_gsp_canvas_invalidate(void *ui,uint16_t id) { (void)ui; if (id==GSP_TOY_BIND_BEAR) invalidations++; return 0; }
int esp_gsp_canvas_stop(void *ui,uint16_t id) { (void)ui; (void)id; return 0; }
void *esp_gsp_timer_create(void *ui,unsigned ms,tick_cb_t cb,void *data)
{ (void)ui; (void)ms; timer_fn=cb; return data; }
int esp_gsp_timer_delete(void *ui,void *timer) { (void)ui; (void)timer; return 0; }

#include "reading/game.h"
const uint8_t *port_pictures(size_t *size) { *size=0; return NULL; }
const uint8_t *port_explore(size_t *size) { *size=0; return NULL; }
const uint8_t *port_course(size_t *size) { *size=0; return NULL; }
bool port_read_aloud(const reading_cue_t *cue) { (void)cue; return true; }
bool learning_result(const char *word,bool hint,bool preview) { (void)preview;(void)word;(void)hint;return true; }
size_t learning_deck(void *dst,size_t n,unsigned *rev) { (void)dst;(void)n;(void)rev;return 0; }
