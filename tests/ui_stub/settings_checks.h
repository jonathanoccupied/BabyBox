// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "controller.h"

static bool restricted;
void port_settings(bool active,toy_t s) { (void)s; restricted=active; }
static bool ai, screen_on=true, confirm_ok, connected, write_error;
static int lean, reboots, saves;
static preferences_t stored={80,65,180}, live;
preferences_t prefs_load(void) { return stored; }
bool prefs_apply(preferences_t p,bool save)
{
    if (live.volume!=p.volume && !port_set_volume(p.volume)) return false;
    live=p;
    if (save && write_error) return false;
    if (save) { stored=p; saves++; }
    return true;
}
bool prefs_online(void) { return connected; }
bool prefs_network(void) { reboots++; return confirm_ok; }
bool prefs_key(void) { bool key=ai; ai=false; return key; }
bool prefs_display(bool on) { screen_on=on; return true; }
static unsigned power_checks,power_requests;
static bool battery;
bool prefs_discharging(void) { ++power_checks; return battery; }
void prefs_shutdown(void) { ++power_requests; }
int prefs_tilt(bool active) { return active ? lean : 0; }
motion_sample_t prefs_motion(bool compass_active)
{
    (void)compass_active;
    return (motion_sample_t){0};
}
unsigned prefs_seed(void) { return 0; }
static void orange(void) { ai=true; tick(40); }
static void test_idle_power(void)
{
    stored=(preferences_t){80,65,30};
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); done();
    battery=true;
    tap(1,1);
    tick(29999); assert(screen_on);
    tick(1); assert(!screen_on);
    tick(599999); assert(!power_requests);
    tick(1); assert(power_requests==1);
    tick(20); assert(power_requests==1);
    tap(38,240); assert(screen_on && ui->state.screen==HOUSE);
    battery=false;
    tick(31000); tick(600000); assert(!screen_on && power_requests==1);
    battery=true;
    tick(30000); tick(300000);
    battery=false; tick(30000);
    battery=true; tick(30000); tick(310000);
    assert(power_requests==1);
    tap(38,240); assert(screen_on);
    ui->settings.value.timeout=0;
    tick(1200000); assert(screen_on && power_requests==1);
    ui->settings.value.timeout=30;
    for (unsigned i=0;i<3;i++) {
        ui->state=(toy_t){.screen=i ? MESSAGES : SONG,.background=!i,
                         .clip=i==2 ? 0x60000000u : 0};
        tick(31000); tick(610000);
        assert(!screen_on && power_requests==1);
        ui->state.paused=true;
        tick(1); tick(599999); assert(power_requests==1);
        tap(38,240); assert(screen_on);
    }
    ui->state=(toy_t){.screen=MOVIE};
    tick(620000); assert(screen_on);
    ui->state=(toy_t){.screen=REC,.saving=true};
    ui->entered=now;
    ui->settings.activity=now-29000;
    tick(5000); assert(screen_on && ui->state.saving);
    ui->state=(toy_t){.screen=HOUSE};
    thinking=true;
    tick(31000); tick(610000); assert(!screen_on && power_requests==1);
    thinking=false;
    tap(38,240); assert(screen_on);
    // A past rejected answer is a UI error, not a pending storage write.
    ui->lesson.unsaved=true;
    now=UINT_MAX-32000;
    tap(1,1); tick(31000); tick(600000);
    assert(!screen_on);
    assert(power_requests==2);
    assert(power_checks<24);
    tap(38,240);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    battery=false;
    live=stored=(preferences_t){80,65,180};
    volume_calls=0;
}
static void test_settings(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); done();
    orange();
    assert(ui->settings.visible && visible[GSP_TOY_BIND_MOVIE] && !visible[GSP_TOY_BIND_HOME]);
    assert(line(20)!=0 && restricted);
    input=(input_t){WAKE,0,0}; tick(10);
    assert(restricted && ui->settings.visible && state.screen==HOUSE);
    down(175,230); down(355,230); up(355,230);
    assert(stored.volume==85 && saves==1);
    down(320,310); down(72,310); up(72,310);
    assert(stored.brightness==20 && saves==2);
    tap(399,405);
    assert(!stored.timeout);
    tick(240000); assert(screen_on);
    tap(399,405);
    assert(stored.timeout==30);
    tap(268,144);
    assert(ui->settings.wifi && !reboots);
    down(309,404); up(INT_MAX,INT_MIN);
    tap(91,403);
    assert(!ui->settings.wifi && !reboots);
    connected=true; tick(1000);
    assert(ui->settings.online);
    tap(268,144); tap(325,404);
    assert(reboots==1 && ui->settings.error);
    confirm_ok=true;
    tap(325,404);
    assert(reboots==2 && !ui->settings.error);
    orange(); assert(!ui->settings.visible && !restricted);
    tick(30010); assert(!screen_on);
    down(38,240); down(38,240); up(38,240); tick(330);
    assert(screen_on && state.screen==HOUSE);
    tick(30010); assert(!screen_on);
    orange(); assert(screen_on && ui->settings.visible);
    write_error=true; tap(275,230);
    assert(ui->settings.error && stored.volume==85);
    write_error=false;
    tap(63,56); tick(180); assert(!ui->settings.visible && !restricted);
    tap(38,240); tick(330); tap(353,378); tick(160);
    assert(ui->lab.page==LAB_SHADOW);
    int before=ui->lab.rabbit_x;
    lean=90;
    for (int i=0;i<25;i++) tick(20);
    assert(ui->lab.rabbit_x>before);
    tick(30010); assert(!screen_on);
    tap(180,180); assert(screen_on);
    orange(); before=ui->lab.rabbit_x;
    tick(700);
    assert(ui->lab.rabbit_x==before && ui->settings.visible);
    lean=0; orange();
    assert(!ui->settings.visible && ui->lab.page==LAB_SHADOW);
    tap(58,56); tick(200); tap(58,56); tick(320);
    assert(state.screen==HOUSE);
    tap(80,80); tick(340); orange(); tick(320); tick(40);
    assert(ui->settings.visible && toy_page(ui->state)==HOUSE);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
    live=stored=(preferences_t){80,65,180};
    volume_calls=0;
}
