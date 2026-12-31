// SPDX-License-Identifier: Apache-2.0
#include "settings.h"
#include "port.h"
#include "motion.h"
#include "bsp/esp_mosaico.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_iris.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "iris_ota_support.h"
#include "nvs.h"
#include <stdatomic.h>

static const char *TAG="xt_prefs";
static atomic_bool pressed;
static int brightness,volume;
static preferences_t saved;

static void button_down(void *handle,void *user)
{
    (void)handle;
    (void)user;
    atomic_store(&pressed,true);
}

bool prefs_key(void) { return atomic_exchange(&pressed,false); }
bool prefs_online(void) { return app_link_connected(); }
unsigned prefs_seed(void) { return esp_random()%6; }

static bool valid(preferences_t p)
{
    return p.volume>=1 && p.volume<=85 && p.brightness>=20 && p.brightness<=100 &&
           (p.timeout==0 || p.timeout==30 || p.timeout==60 || p.timeout==180);
}

static esp_err_t save_settings(preferences_t p)
{
    nvs_handle_t ns;
    esp_err_t err=nvs_open(TAG,NVS_READWRITE,&ns);
    if (err!=ESP_OK) return err;
    uint32_t bits=p.volume | (p.brightness<<8) | (p.timeout<<16);
    err=nvs_set_u32(ns,"prefs_v1",bits);
    if (err==ESP_OK) err=nvs_commit(ns);
    nvs_close(ns);
    if (err==ESP_OK) saved=p;
    return err;
}

bool prefs_apply(preferences_t p,bool save)
{
    if (!valid(p)) return false;
    if (p.volume!=volume && !port_set_volume(p.volume)) return false;
    volume=p.volume;
    if (brightness!=p.brightness) {
        if (bsp_display_brightness_set(p.brightness)!=ESP_OK) return false;
        brightness=p.brightness;
    }
    if (save && (saved.volume!=p.volume || saved.brightness!=p.brightness || saved.timeout!=p.timeout)) {
        esp_err_t err=save_settings(p);
        if (err!=ESP_OK) {
            ESP_LOGW(TAG,"Preferences not saved: %s",esp_err_to_name(err));
            return false;
        }
    }
    return true;
}

preferences_t prefs_load(void)
{
    button_handle_t buttons[BSP_BUTTON_NUM]={0};
    int count=0;
    if (bsp_iot_button_create(buttons,&count,BSP_BUTTON_NUM)!=ESP_OK || count<=BSP_BUTTON_AI ||
        iot_button_register_cb(buttons[BSP_BUTTON_AI],BUTTON_PRESS_DOWN,NULL,button_down,NULL)!=ESP_OK)
        ESP_LOGE(TAG,"AI button unavailable");
    else ESP_LOGI(TAG,"AI button ready");
    nvs_handle_t ns;
    saved=(preferences_t){80,65,60};
    esp_err_t err=nvs_open(TAG,NVS_READONLY,&ns);
    if (err==ESP_OK) {
        uint32_t bits=0;
        err=nvs_get_u32(ns,"prefs_v1",&bits);
        nvs_close(ns);
        preferences_t p={bits&255,(bits>>8)&255,bits>>16};
        if (err==ESP_OK && valid(p)) saved=p;
    }
    if (err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND) ESP_LOGW(TAG,"Preferences unavailable");
    if (!prefs_apply(saved,false)) ESP_LOGW(TAG,"Could not restore all settings");
    return saved;
}

bool prefs_display(bool on)
{
    // Keep TE, GSP and touch running. Zero AMOLED emission needs no panel
    // reset or first-frame redraw when a child wakes the screen.
    return bsp_display_brightness_set(on ? (brightness ? brightness : 65) : 0)==ESP_OK;
}

bool prefs_network(void)
{
    // Only the retained system UI handles shared credentials.
    return iris_ota_support_enter_recovery()==ESP_OK;
}

// The gauge's first profile check can take time. Keep it off the render task.
enum { GAUGE_COLD, GAUGE_STARTING, GAUGE_READY };
static atomic_int gauge;

static void start_gauge(void *arg)
{
    (void)arg;
    atomic_store(&gauge,bsp_battery_init()==ESP_OK ? GAUGE_READY : GAUGE_COLD);
    vTaskDelete(NULL);
}

static bool gauge_ready(void)
{
    int state=atomic_load(&gauge);
    if (state==GAUGE_COLD) {
        atomic_store(&gauge,GAUGE_STARTING);
        if (xTaskCreate(start_gauge,"idle_gauge",4096,NULL,2,NULL)!=pdPASS)
            atomic_store(&gauge,GAUGE_COLD);
    }
    return state==GAUGE_READY;
}

static bool system_idle(void)
{
    static esp_iris_status_t status; // Render task only. Keep the snapshot off its stack.
    if (esp_iris_get_status(&status)!=ESP_OK || !status.started ||
        status.lifecycle!=ESP_IRIS_LIFECYCLE_RUNNING || status.link_connected ||
        status.session_ready || status.crash_recovery_pending || status.crash_loop_triggered)
        return false;
    esp_iris_ota_status_t ota={0};
    esp_err_t err=esp_iris_ota_get_status(&ota);
#if CONFIG_ESP_IRIS_OTA_DEFAULT_VIA_RECOVERY && !CONFIG_ESP_IRIS_OTA
    // Only Vibe Mode has the OTA writer in the application-only configuration.
    if (err==ESP_ERR_NOT_SUPPORTED) return true;
#endif
    return err==ESP_OK && !ota.active;
}

bool prefs_discharging(void)
{
    int16_t mv=0,ma=0;
    float temperature=0;
    // The BQ27220 reports positive charge current and can return zero on error.
    return system_idle() && gauge_ready() &&
           bsp_battery_read_basic(&mv,&ma,&temperature)==ESP_OK &&
           mv>=2500 && mv<=4600 && ma<0;
}

void prefs_shutdown(void)
{
    if (!app_link_begin_shutdown()) return;
    if (prefs_discharging() && !atomic_load(&pressed)) {
        ESP_LOGI(TAG,"Idle battery shutdown");
        if (bsp_power_set_shutdown(true)==ESP_OK) vTaskDelay(pdMS_TO_TICKS(500));
        // If external power kept us alive, release the open-drain latch.
        if (bsp_power_set_shutdown(false)!=ESP_OK) ESP_LOGE(TAG,"Shutdown release failed");
        else ESP_LOGW(TAG,"Power still present, shutdown deferred");
    }
    app_link_cancel_shutdown();
}

static struct {
    roll_t roll,pitch;
    pulse_t pulse;
    motion_sample_t sample;
    bool ready,started,failed;
    unsigned last,errors;
} imu;

static struct {
    heading_t zero;
    unsigned last,errors;
    bool ready,failed;
    int value;
} mag;

static void end_compass(bool failed)
{
    if (mag.ready && bsp_magnetometer_deinit(BSP_MAGNETOMETER_0)!=ESP_OK)
        ESP_LOGW(TAG,"Compass stop failed");
    mag.ready=false;
    mag.failed=failed;
    mag.zero=(heading_t){0};
    mag.value=0;
    mag.errors=0;
}

// The BMM150 regular preset is slower than the IMU. A failed device is
// retried only on a later visit, without taking tilt or touch offline.
static int read_compass(void)
{
    if (mag.failed) return 0;
    if (!mag.ready) {
        if (bsp_magnetometer_init(BSP_MAGNETOMETER_0)!=ESP_OK) {
            ESP_LOGW(TAG,"Compass unavailable");
            mag.failed=true;
            return 0;
        }
        mag.ready=true;
    } else if (port_now()-mag.last<100) return mag.value;
    mag.last=port_now();
    struct bmm150_mag_data d;
    if (bsp_magnetometer_read(BSP_MAGNETOMETER_0,&d)!=ESP_OK) {
        mag.value=0;
        if (++mag.errors>=5) {
            ESP_LOGW(TAG,"Compass disconnected");
            end_compass(true);
        }
    } else {
        mag.errors=0;
        mag.value=motion_heading(&mag.zero,d.x,d.y);
    }
    return mag.value;
}

static bool begin_motion(void)
{
    if (!imu.ready) imu.ready=bsp_imu_init()==ESP_OK;
    if (!imu.ready || bsp_imu_start(NULL)!=ESP_OK) {
        ESP_LOGW(TAG,"Motion unavailable, touch enabled");
        imu.failed=true;
        return false;
    }
    imu.started=true;
    imu.last=port_now();
    imu.errors=0;
    imu.roll=(roll_t){0};
    imu.pitch=(roll_t){0};
    imu.pulse=(pulse_t){0};
    return true;
}

static void end_motion(void)
{
    end_compass(false);
    if (imu.started && bsp_imu_stop()!=ESP_OK) ESP_LOGW(TAG,"Motion stop failed");
    imu.started=false;
    imu.sample=(motion_sample_t){0};
}

int prefs_tilt(bool active)
{
    imu.sample.pulse=false;
    if (!active || imu.failed) {
        if (imu.started) end_motion();
        if (!active) imu.failed=false;
        return 0;
    }
    if (!imu.started && !begin_motion()) return 0;
    unsigned now=port_now(),delta=now-imu.last;
    if (delta<16) return imu.errors ? 0 : imu.roll.lean;
    imu.last=now;
    float ax,ay,az,gx,gy,gz;
    if (bsp_imu_get_accel(&ax,&ay,&az)!=ESP_OK || bsp_imu_get_gyro(&gx,&gy,&gz)!=ESP_OK) {
        imu.sample=(motion_sample_t){0};
        if (++imu.errors>=5) {
            imu.failed=true;
            end_motion();
        }
        return 0;
    }
    imu.errors=0;
    imu.sample=(motion_sample_t){
        .pitch=roll_update(&imu.pitch,-ay,gx,delta),
        .turn=delta>150 ? 0 : motion_turn(gz),
        .pulse=motion_pulse(&imu.pulse,ax,ay,az,delta)
    };
    return roll_update(&imu.roll,ax,gy,delta);
}

motion_sample_t prefs_motion(bool compass_active)
{
    motion_sample_t sample=imu.sample;
    imu.sample.pulse=false;
    if (!compass_active || !imu.started) {
        if (mag.ready || mag.failed) end_compass(false);
    } else if (!imu.errors) sample.compass=read_compass();
    return sample;
}
