// SPDX-License-Identifier: Apache-2.0
#pragma once

// Capture the production RGB565 draw callback, including clipped strips.
static void capture_page(const char *name)
{
    if (!getenv("LAB_CAPTURE")) return;
    char path[128];
    int n=snprintf(path,sizeof path,"build-tests/adventure-%s.rgb565",name);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *file=fopen(path,"wb");
    assert(file);
    static uint16_t strip[WIDTH*15];
    for (int y=0;y<HEIGHT;y+=15) {
        esp_gsp_canvas_surface_t surface={.pixels=strip,.stride_bytes=WIDTH*2,.x=0,.y=y,
            .width=WIDTH,.height=15,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
        draw_fn(&surface,ctx);
        assert(fwrite(strip,1,sizeof strip,file)==sizeof strip);
    }
    assert(!fclose(file));
}

static void settle(unsigned ms)
{
    for (unsigned i=0;i<ms;i+=20) tick(20);
}

static void solve(lab_page_t page,int stage)
{
    if (page==LAB_BALL) {
        tap(91,145);
    } else if (page==LAB_WATER) {
        int count=stage==3 ? 3 : 2;
        for (int i=0;i<count;i++) {
            tap(stage==3 ? 240 : stage==1 && i ? 400 : 80,160);
            settle(1800);
        }
    } else if (page==LAB_BALANCE) {
        if (stage==1) tap(368,130);
        else {
            int start=stage==2 ? 176 : 112;
            down(start,190); down(288-start,190); up(288-start,190);
        }
    } else {
        static const int from[]={196,270,155},to[]={155,188,225};
        down(from[stage-1],250); down(to[stage-1],250); up(to[stage-1],250);
    }
    settle(2000);
}

static void test_adventures(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); done();
    orange(); capture_page("settings");
    tap(300,144); capture_page("network");
    tap(58,56); tap(58,56);
    tap(38,240); settle(400);
    assert(ui->lab.page==LAB_MENU);
    capture_page("menu");
    for (unsigned game=LAB_BALL;game<=LAB_SHADOW;game++) {
        tap(game%2 ? 126 : 353,game<=2 ? 196 : 378); settle(200);
        for (int stage=1;stage<=3;stage++) {
            char name[42];
            snprintf(name,sizeof name,"%u-%d",game,stage);
            assert(ui->lab.page==game && ui->lab.level==stage && !ui->lab.solved);
            capture_page(name);
            solve(game,stage);
            assert(ui->lab.solved);
            snprintf(name,sizeof name,"%u-%d-solved",game,stage);
            capture_page(name);
            tap(155,410); settle(200);
            assert(!ui->lab.solved && ui->lab.level==stage);
            tap(325,410); settle(200);
        }
        assert(ui->lab.level==4 && ui->lab.completed[game]==7);
        tap(58,56); settle(200);
        assert(ui->lab.page==LAB_MENU);
    }
    tap(126,196); settle(250);
    assert(ui->lab.variant==1 && ui->lab.level==4);
    tap(58,56); settle(200); tap(58,56); settle(350);
    assert(state.screen==HOUSE);
    tap(38,240); settle(400); tap(126,196); settle(150);
    // Two visits before returning home must advance this world twice.
    assert(ui->lab.variant==2 && ui->lab.next_variant[LAB_WATER]==1);
    assert(ui->lab.level==4 && ui->lab.completed[LAB_BALL]==7);
    tap(240,56); settle(150); tap(422,56); settle(150);
    tap(403,410); settle(150);
    assert(!ui->lab.picker && ui->lab.level==30);
    tap(240,56); settle(160); tap(422,56); settle(160); tap(238,212); settle(160);
    assert(ui->lab.level==4);
    // Variant 2 mirrors the garden vertically. Collect the star, then head right.
    tap(240,260); settle(720);
    tap(420,260); settle(140);
    down(325,410); settle(1400);
    assert(ui->lab.solved);
    assert(ui->lab.completed[LAB_BALL]&8);
    up(325,410); settle(180);
    tap(240,56); settle(160); tap(422,56); settle(160); tap(405,410); settle(160);
    tap(325,410); settle(150);
    assert(ui->lab.page==LAB_MENU && ui->lab.completed[LAB_BALL]==15);
    tap(58,56); settle(350);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    puts("Settings, Wi-Fi, 12 stage solutions, retries, variations and exit PASS");
}

const uint8_t *port_lab_hints(size_t *size)
{
    *size=0; // Simulate an older library. The visual guide must still work.
    return NULL;
}

const uint8_t *port_lab_audio(size_t *size)
{
    static uint8_t cues[100000];
    static size_t count;
    if (!count) {
        FILE *file=fopen("media/lab.bin","rb");
        assert(file);
        count=fread(cues,1,sizeof cues,file);
        assert(count>0 && feof(file) && !ferror(file) && !fclose(file));
    }
    *size=count;
    return cues;
}
