// SPDX-License-Identifier: Apache-2.0
// Included by the board adapter test. Never access a real power latch here.
enum { ESP_IRIS_LIFECYCLE_RUNNING=2, ESP_ERR_NOT_SUPPORTED=4, pdPASS=1 };
#define CONFIG_ESP_IRIS_OTA_DEFAULT_VIA_RECOVERY 1
#define pdMS_TO_TICKS(t) (t)
typedef struct {
    bool started,link_connected,session_ready,crash_recovery_pending,crash_loop_triggered;
    int lifecycle;
} esp_iris_status_t;
typedef struct { bool active; } esp_iris_ota_status_t;
static esp_iris_status_t session={.started=true,.lifecycle=ESP_IRIS_LIFECYCLE_RUNNING};
static int16_t mv=3770,ma=-100;
static int status_err,ota_err,battery_err,init_err,latch_err;
static bool updating,busy,locked,blocked;
static unsigned assertions,releases,delays;
static int esp_iris_get_status(esp_iris_status_t *out) { *out=session; return status_err; }
static int esp_iris_ota_get_status(esp_iris_ota_status_t *out)
{ out->active=updating; return ota_err; }
static int bsp_battery_init(void) { return init_err; }
static int bsp_battery_read_basic(int16_t *v,int16_t *a,float *c)
{ *v=mv; *a=ma; *c=28; return battery_err; }
static int xTaskCreate(void (*fn)(void *),const char *name,unsigned size,void *arg,
                       unsigned priority,void *output)
{
    assert(name && size && priority && !output);
    if (blocked) return 0;
    fn(arg);
    return pdPASS;
}
static void vTaskDelete(void *handle) { assert(!handle); }
static void vTaskDelay(unsigned ms) { assert(ms>0 && ms<=1000 && locked); delays++; }
bool app_link_begin_shutdown(void) { assert(!locked); return locked=!busy; }
void app_link_cancel_shutdown(void) { assert(locked); locked=false; }
static int bsp_power_set_shutdown(bool on)
{
    assert(locked);
    if (on) assertions++; else releases++;
    return latch_err;
}
static void check_power(void)
{
    blocked=true; assert(!prefs_discharging()); blocked=false;
    init_err=1; assert(!prefs_discharging()); init_err=0;
    (void)prefs_discharging();
    assert(prefs_discharging());
    session.link_connected=true; assert(!prefs_discharging()); session.link_connected=false;
    session.session_ready=true; assert(!prefs_discharging()); session.session_ready=false;
    session.crash_recovery_pending=true; assert(!prefs_discharging()); session.crash_recovery_pending=false;
    session.lifecycle=1; assert(!prefs_discharging()); session.lifecycle=2;
    status_err=1; assert(!prefs_discharging()); status_err=0;
    ota_err=1; assert(!prefs_discharging()); ota_err=0;
    updating=true; assert(!prefs_discharging()); updating=false;
    battery_err=1; assert(!prefs_discharging()); battery_err=0;
    mv=0; assert(!prefs_discharging()); mv=3710;
    ma=0; assert(!prefs_discharging());
    ma=109; prefs_shutdown(); assert(!assertions && !locked);
    ma=-100; ota_err=ESP_ERR_NOT_SUPPORTED; assert(prefs_discharging());
    busy=true; prefs_shutdown(); assert(!assertions && !locked); busy=false;
    key(NULL,NULL); prefs_shutdown(); assert(!assertions && !locked && prefs_key());
    prefs_shutdown(); assert(assertions==1 && releases==1 && !locked && delays==1);
    latch_err=1; prefs_shutdown(); assert(assertions==2 && releases==2 && !locked && delays==1);
}
