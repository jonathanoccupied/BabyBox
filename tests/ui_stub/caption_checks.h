// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "captions/caption.h"
static const char *transcript="";
static unsigned caption_version;
static uint8_t font_data[1200000];
static size_t font_bytes;

const uint8_t *port_caption_font(size_t *size)
{
    if (!font_bytes) {
        FILE *source=fopen("components/app_hello/captions/zh24.bin","rb");
        assert(source);
        font_bytes=fread(font_data,1,sizeof font_data,source);
        assert(font_bytes>900000 && feof(source));
        assert(!fclose(source));
    }
    *size=font_bytes;
    return font_data;
}

unsigned port_caption(char *dst,size_t capacity)
{
    snprintf(dst,capacity,"%s",transcript);
    return caption_version;
}

static uint16_t canvas[WIDTH*HEIGHT];

static void draw_caption_frame(void)
{
    esp_gsp_canvas_surface_t r={.pixels=canvas,.x=0,.y=0,.width=WIDTH,.height=HEIGHT,
        .stride_bytes=WIDTH*2,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    bear_draw(&r,ctx);
    static uint16_t clipped[80*14];
    r.pixels=clipped; r.x=218; r.y=375; r.width=13; r.height=80; r.stride_bytes=28;
    bear_draw(&r,ctx);
    for (int y=0;y<r.height;y++) {
        assert(!memcmp(clipped+y*14,canvas+(375+y)*WIDTH+218,26));
        assert(!clipped[y*14+13]);
    }
}

static void caption_text(const char *text)
{
    transcript=text;
    caption_version++;
    tick(60);
    draw_caption_frame();
}

static int white_pixels(int from,int to)
{
    int n=0;
    for (int i=from*WIDTH;i<to*WIDTH;i++) n+=canvas[i]==0xffff;
    return n;
}

static void check_heading_weight(void)
{
    caption_t font={0};
    caption_init(&font);
    memset(canvas,0,sizeof canvas);
    const char *title="月亮 Moon 星星很漂亮";
    int plain=caption_label(&font,canvas,1,1,144,24,title,0xffff,0,LABEL_REGULAR);
    int heavy=caption_label(&font,canvas,1,26,144,24,title,0xffff,0,LABEL_BOLD);
    assert(plain==heavy && heavy>120 && heavy<=144);
    assert(white_pixels(26,50)>white_pixels(1,25)*1.25);
    for (int y=0;y<51;y++)
        assert(!canvas[y*WIDTH] && !canvas[y*WIDTH+145]);
    assert(!white_pixels(25,26) && !white_pixels(50,51));
    assert(!caption_label(&font,canvas,WIDTH-15,HEIGHT-24,15,24,"中",1,0,LABEL_BOLD));
    assert(caption_label(&font,canvas,WIDTH-24,HEIGHT-24,24,24,"中",1,0,LABEL_BOLD)==24);
    // Reserve a compact, tabular duration column. The colon needs less room.
    assert(caption_label(&font,canvas,390,70,80,24,"9:02",0xffff,0,LABEL_TIME)==47);
    assert(caption_label(&font,canvas,390,95,80,24,"180:00",0xffff,0,LABEL_TIME)==73);
    memset(canvas,0,sizeof canvas);
}

static void test_captions(void)
{
    check_heading_weight();
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(30); tap(240,240); tick(350);
    draw_caption_frame();
    assert(white_pixels(390,460)>32); // Local greeting uses no network text.
    done();
    caption_text("小特");
    assert(white_pixels(390,460)>32);
    assert(!white_pixels(0,375) && !white_pixels(460,480));
    caption_text("小特，我想知道，天上的云朵为什么会飘来飘去呢？");
    assert(white_pixels(375,418)>32 && white_pixels(418,460)>32);
    caption_text("第一句\n第二句\n最后一句");
    static uint16_t last[WIDTH*85];
    memcpy(last,canvas+375*WIDTH,sizeof last);
    caption_text("第二句\n最后一句");
    assert(!memcmp(last,canvas+375*WIDTH,sizeof last));
    caption_text("小特\xf0\x9f\xa7\xb8\xe4\xb8");
    assert(white_pixels(390,460)>32);
    caption_text("");
    assert(!white_pixels(375,460));
    caption_text("我听到了");
    memcpy(last,canvas+375*WIDTH,sizeof last);
    input=(input_t){.action=LISTEN,.clip=0x60000001}; tick(120);
    draw_caption_frame();
    assert(!white_pixels(375,460)); // Never relabel stale ASR as the bear's words.
    caption_text("我听到了");
    assert(memcmp(last,canvas+375*WIDTH,sizeof last));
    done();
    draw_caption_frame();
    assert(!white_pixels(375,460)); // A stale answer must not become the child's next turn.
    caption_text("");
    assert(!white_pixels(375,460));
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}
