// SPDX-License-Identifier: Apache-2.0
// Board driver contract. Device I/O is substituted, never invoked on a host.
#include "settings.h"
#include "port.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef int esp_err_t;
typedef unsigned nvs_handle_t;
typedef void *button_handle_t;
enum { ESP_OK, ESP_ERR_NVS_NOT_FOUND, NVS_READONLY, NVS_READWRITE, BUTTON_PRESS_DOWN };
enum { BSP_BUTTON_AI, BSP_BUTTON_NUM };
#define ESP_LOGE(tag,...) ((void)(tag))
#define ESP_LOGW(tag,...) ((void)(tag))
#define ESP_LOGI(tag,...) ((void)(tag))
static unsigned now,stored,level,commits,reads;
static int panel,write_error,boot_error,sensor_error,stops;
static bool missing=true,silent;
static float accel_y,accel_z=1,gyro_z;
static int mag_init_error,mag_read_error,mag_starts,mag_stops,mag_reads;
enum { BSP_MAGNETOMETER_0 };
struct bmm150_mag_data { int16_t x,y,z; };
static struct bmm150_mag_data field={40,0,30};
static int bsp_magnetometer_init(int id)
{
    assert(id==BSP_MAGNETOMETER_0);
    mag_starts++;
    return mag_init_error;
}
static int bsp_magnetometer_read(int id,struct bmm150_mag_data *data)
{
    assert(id==BSP_MAGNETOMETER_0);
    mag_reads++;
    *data=field;
    return mag_read_error;
}
static int bsp_magnetometer_deinit(int id)
{
    assert(id==BSP_MAGNETOMETER_0);
    mag_stops++;
    return 0;
}
static void (*key)(void *,void *);

unsigned port_now(void) { return now; }
bool port_set_volume(unsigned value) { if (!silent) level=value; return !silent; }
bool app_link_connected(void) { return true; }
static unsigned esp_random(void) { return 173; }
static int bsp_iot_button_create(void **out,int *n,int cap)
{
    assert(cap==1);
    out[0]=&now;
    *n=1;
    return 0;
}
static int iot_button_register_cb(void *button,int kind,void *args,void (*cb)(void *,void *),void *ctx)
{
    assert(button==&now && kind==BUTTON_PRESS_DOWN && !args && !ctx);
    key=cb;
    return 0;
}
static int bsp_display_brightness_set(int value) { panel=value; return 0; }
static int iris_ota_support_enter_recovery(void) { return boot_error; }
static int nvs_open(const char *ns,int mode,nvs_handle_t *h)
{
    assert(!strcmp(ns,"xt_prefs"));
    *h=17;
    return mode==NVS_READONLY && missing ? ESP_ERR_NVS_NOT_FOUND : 0;
}
static int nvs_get_u32(nvs_handle_t h,const char *name,uint32_t *bits)
{
    assert(h==17 && !strcmp(name,"prefs_v1"));
    *bits=stored;
    return 0;
}
static int nvs_set_u32(nvs_handle_t h,const char *name,uint32_t bits)
{
    assert(h==17 && !strcmp(name,"prefs_v1"));
    if (write_error) return write_error;
    stored=bits;
    missing=false;
    return 0;
}
static int nvs_commit(nvs_handle_t h) { assert(h==17); ++commits; return 0; }
static void nvs_close(nvs_handle_t h) { assert(h==17); }
static int bsp_imu_init(void) { return sensor_error; }
static int bsp_imu_start(void *config) { assert(!config); return sensor_error; }
static int bsp_imu_stop(void) { stops++; return 0; }
static int bsp_imu_get_accel(float *x,float *y,float *z)
{
    *x=++reads>10 ? -.5f : 0;
    *y=accel_y; *z=accel_z;
    return sensor_error;
}
static int bsp_imu_get_gyro(float *x,float *y,float *z)
{
    *x=0; *y=0; *z=gyro_z;
    return sensor_error;
}

#include "test_power_driver.h"
#include "board_settings.c"

static void check_imu(void)
{
    sensor_error=1;
    assert(!prefs_tilt(true));
    assert(!prefs_tilt(false));
    sensor_error=0;
    assert(!prefs_tilt(true));
    for (int i=0;i<25;i++) { now+=20; prefs_tilt(true); }
    assert(prefs_tilt(true)==100);
    sensor_error=1;
    for (int i=0;i<6;i++) { now+=20; assert(!prefs_tilt(true)); }
    assert(stops==1);
    prefs_tilt(false);
    sensor_error=0;
    assert(!prefs_tilt(true));
    now+=20;
    assert(!prefs_tilt(true));
    assert(!prefs_tilt(false) && stops==2);
}

static motion_sample_t frame(bool compass)
{
    now+=20;
    prefs_tilt(true);
    return prefs_motion(compass);
}

static void check_motion(void)
{
    reads=0;
    assert(!prefs_motion(true).compass && !mag_starts);
    for (int i=0;i<15;i++) assert(!frame(false).pulse);
    accel_y=.37f;
    gyro_z=-60;
    motion_sample_t m={0};
    for (int i=0;i<20;i++) m=frame(false);
    assert(m.pitch>=95 && m.turn>53 && !m.compass && !m.pulse);
    assert(!mag_starts && !mag_reads);
    accel_z=1.38f;
    assert(frame(false).pulse);
    assert(!prefs_motion(false).pulse);
    accel_z=1;
    assert(!frame(true).compass && mag_starts==1 && mag_reads==1);
    field=(struct bmm150_mag_data){32,24,30};
    for (int i=0;i<8;i++) m=frame(true);
    assert(m.compass>53 && mag_reads==2);
    assert(!frame(false).compass && mag_stops==1);

    mag_init_error=1;
    for (int i=0;i<9;i++) assert(!frame(true).compass);
    assert(mag_starts==2 && frame(false).pitch>=95);
    mag_init_error=0;
    mag_read_error=1;
    for (int i=0;i<40;i++) assert(!frame(true).compass);
    assert(mag_starts==3 && mag_stops==2 && frame(false).pitch>=95);
    mag_read_error=0;
    assert(!frame(true).compass && mag_starts==4);
    sensor_error=1;
    for (int i=0;i<7;i++) {
        m=frame(true);
        assert(!m.pitch && !m.turn && !m.compass && !m.pulse);
    }
    assert(mag_stops==3);
    sensor_error=0;
    prefs_tilt(false);
    assert(!frame(true).compass && mag_starts==5);
    prefs_tilt(false);
    assert(mag_stops==4 && !prefs_motion(false).turn);
}

int main(void)
{
    preferences_t p=prefs_load();
    assert(p.volume==80 && p.brightness==65 && p.timeout==60 && !commits);
    assert(key && !prefs_key());
    key(NULL,NULL);
    assert(prefs_key() && !prefs_key() && prefs_online());
    assert(prefs_seed()<6);
    assert(!prefs_apply((preferences_t){0,20,30},true));
    assert(!prefs_apply((preferences_t){85,120,30},true));
    assert(!prefs_apply((preferences_t){80,45,999},true));
    p=(preferences_t){15,90,60};
    assert(prefs_apply(p,false) && !commits && panel==90 && level==15);
    assert(prefs_apply(p,true) && commits==1);
    assert(prefs_apply(p,true) && commits==1);
    p=prefs_load();
    assert(p.volume==15 && p.brightness==90 && p.timeout==60);
    assert(prefs_display(false) && !panel);
    assert(prefs_display(true) && panel==90);
    write_error=1;
    p.timeout=0;
    assert(!prefs_apply(p,true) && commits==1);
    write_error=0;
    silent=true;
    p.volume=33;
    assert(!prefs_apply(p,true) && commits==1);
    silent=false;
    stored=UINT32_MAX;
    p=prefs_load();
    assert(p.volume==80 && p.brightness==65 && p.timeout==60);
    assert(prefs_network());
    boot_error=1;
    assert(!prefs_network());
    check_imu();
    check_motion();
    check_power();
    puts("AI button, restored NVS preferences, screen, recovery and IMU adapter PASS");
}
