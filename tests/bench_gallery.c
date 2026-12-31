// SPDX-License-Identifier: Apache-2.0
// Host-only controller benchmark. Reuse the same render callbacks and mocked
// thumbnail source as the integration tests. No network, codec or display I/O.
#define main controller_suite
#include "test_ui.c"
#undef main
#include <inttypes.h>
#include <time.h>

enum { WARMUP=32, RUNS=800, FRAMES=11 };
static uint64_t switch_ns[RUNS], draw_ns[RUNS*FRAMES], total_ns[RUNS];
static uint16_t panel[WIDTH*HEIGHT];

static uint64_t clock_ns(void)
{
#ifdef __APPLE__
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
#else
    struct timespec ts;
    assert(clock_gettime(CLOCK_MONOTONIC,&ts)==0);
    return (uint64_t)ts.tv_sec*1000000000+ts.tv_nsec;
#endif
}

static int compare_ns(const void *a,const void *b)
{
    uint64_t x=*(const uint64_t *)a,y=*(const uint64_t *)b;
    return (x>y)-(x<y);
}

static void report(const char *name,uint64_t *samples,size_t count)
{
    qsort(samples,count,sizeof *samples,compare_ns);
    printf("%s  n=%zu  p50=%" PRIu64 "ns  p95=%" PRIu64 "ns\n",
           name,count,samples[count/2],samples[count*95/100]);
}

static void measure(bool horizontal)
{
    app_hello_handle_t ui=NULL;
    movies=8;
    audio_count=8;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(90,90); tick(350);
    const esp_gsp_canvas_surface_t rect={.pixels=panel,.stride_bytes=2*WIDTH,.x=0,.y=0,
        .width=WIDTH,.height=HEIGHT,.pixel_format=ESP_GSP_CANVAS_PIXEL_RGB565};
    for (int i=-WARMUP;i<RUNS;i++) {
        int start=i%2 ? 110 : 350;
        uint64_t begin=clock_ns();
        uint64_t started=begin;
        if (horizontal) {
            down(start,170);
            down(460-start,170);
            up(460-start,170);
        } else drag(start,460-start);
        uint64_t elapsed=clock_ns()-begin;
        if (i>=0) switch_ns[i]=elapsed;
        for (int frame_no=0;frame_no<FRAMES;frame_no++) {
            tick(20);
            begin=clock_ns();
            draw_fn(&rect,ctx);
            elapsed=clock_ns()-begin;
            if (i>=0) draw_ns[i*FRAMES+frame_no]=elapsed;
        }
        if (i>=0) total_ns[i]=clock_ns()-started;
        if (horizontal && !(i%2)) assert(panel[69*WIDTH+230]!=panel[124*WIDTH+230]);
        else assert(panel[170*WIDTH+180]==(i%2 ? 101 : 105));
    }
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    report(horizontal ? "horizontal swipe and 11 full frames" : "vertical swipe and 11 full frames",total_ns,RUNS);
    report("gesture and page preparation",switch_ns,RUNS);
    report("full canvas composition",draw_ns,RUNS*FRAMES);
}


int main(void)
{
    measure(false);
    measure(true);
}
