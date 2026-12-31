// SPDX-License-Identifier: Apache-2.0
#include "wifi.h"
#include "app_link.h"
#include "link_internal.h"
#include <assert.h>

static wifi_ps_type_t ps;
static bool fail_get, fail_set;
static unsigned writes;
int esp_wifi_get_ps(wifi_ps_type_t *mode)
{
    if (fail_get) return ESP_FAIL;
    *mode=ps;
    return ESP_OK;
}
int esp_wifi_set_ps(wifi_ps_type_t mode)
{
    ++writes;
    if (fail_set) return ESP_FAIL;
    ps=mode;
    return ESP_OK;
}

static void playback_power(void)
{
    link_wifi_stream(true);
    link_wifi_stream(false);
    assert(!writes && ps==WIFI_PS_NONE);
    ps=WIFI_PS_MAX_MODEM;
    fail_get=true;
    link_wifi_stream(true);
    link_wifi_stream(false);
    assert(!writes && ps==WIFI_PS_MAX_MODEM);
    fail_get=false;
    fail_set=true;
    link_wifi_stream(true);
    link_wifi_stream(false);
    assert(writes==1 && ps==WIFI_PS_MAX_MODEM);
    fail_set=false;
    link_wifi_stream(true);
    assert(ps==WIFI_PS_NONE);
    link_wifi_stream(false);
    link_wifi_stream(false);
    assert(writes==3 && ps==WIFI_PS_MAX_MODEM);
    ps=WIFI_PS_MIN_MODEM;
    link_wifi_stream(true);
    assert(ps==WIFI_PS_NONE);
    fail_set=true;
    link_wifi_stream(false);
    fail_set=false;
    link_wifi_stream(false);
    assert(ps==WIFI_PS_MIN_MODEM);
}

static int failed_step, step, acquired, connects, dropped, synced;
static handler_t handlers[4];
static void (*tick)(void *);
static time_t clock_s;
static bool ready, key, wifi_up;
static int attempt(void) { return ++step == failed_step ? ESP_FAIL : ESP_OK; }
static int acquire(void) { if (attempt()) return ESP_FAIL; acquired++; return ESP_OK; }
static int release(void) { assert(acquired > 0); acquired--; return ESP_OK; }

time_t fake_time(time_t *t) { (void)t; return clock_s; }
void esp_log_level_set(const char *name, int level)
{
    assert(!strcmp(name, "HTTP_CLIENT") && level <= ESP_LOG_WARN);
}
int xTaskCreate(void (*run)(void *), const char *name, unsigned stack, void *ctx, int pri, void *ret)
{
    (void)name; (void)stack; (void)pri; (void)ret;
    if (attempt()) return 0;
    run(ctx);
    return pdPASS;
}
void vTaskDelete(void *task) { assert(!task); }
void *heap_caps_calloc_prefer(size_t n, size_t bytes, size_t caps, ...)
{
    assert(caps == 2);
    return attempt() ? NULL : calloc(n, bytes);
}
int app_config_load_wifi(app_config_wifi_t *wifi)
{
    strcpy(wifi->ssid, "Test");
    strcpy(wifi->password, "exampleonly");
    return attempt();
}
void vTaskDelay(unsigned ticks) { assert(ticks >= 2000); }
int esp_netif_init(void) { return attempt(); }
int esp_event_loop_create_default(void) { return attempt() ? ESP_FAIL : ESP_ERR_INVALID_STATE; }
esp_netif_t *esp_netif_new(esp_netif_config_t *cfg) { (void)cfg; return acquire() ? NULL : &step; }
int esp_netif_attach_wifi_station(esp_netif_t *station) { assert(station); return attempt(); }
int esp_wifi_set_default_wifi_sta_handlers(void) { return attempt(); }
void esp_netif_destroy_default_wifi(esp_netif_t *station) { assert(station); release(); }
int esp_wifi_init(wifi_init_config_t *cfg) { assert(!cfg->nvs_enable); return acquire(); }
int esp_wifi_set_storage(int storage) { assert(storage == WIFI_STORAGE_RAM); return attempt(); }
int esp_wifi_set_mode(int mode) { assert(mode == WIFI_MODE_STA); return attempt(); }
int esp_wifi_set_config(int iface, wifi_config_t *config)
{
    assert(iface == WIFI_IF_STA && !strcmp((char *)config->sta.ssid, "Test"));
    assert(!strcmp((char *)config->sta.password, "exampleonly"));
    return attempt();
}
int esp_wifi_start(void) { wifi_up = acquire() == ESP_OK; return wifi_up ? ESP_OK : ESP_FAIL; }
static unsigned sync_started;
void media_sync_start(void) { sync_started++; }
static unsigned loaded;
bool link_prepare_key(bool create)
{
    ++loaded;
    assert(wifi_up==create);
    if (create) key=attempt()==ESP_OK;
    return key;
}
int esp_wifi_connect(void) { assert(wifi_up); connects++; return ESP_OK; }
int esp_wifi_disconnect(void) { dropped++; return ESP_OK; }
int esp_wifi_stop(void) { wifi_up = false; return release(); }
int esp_wifi_deinit(void) { return release(); }
int esp_netif_sntp_init(esp_sntp_config_t *cfg)
{
    assert(!cfg->start && !cfg->wait_for_sync);
    return acquire();
}
int esp_netif_sntp_start(void) { synced++; return ESP_OK; }
void esp_netif_sntp_deinit(void) { release(); }
int esp_event_handler_instance_register(esp_event_base_t base, int id, handler_t handler,
                                        void *ctx, esp_event_handler_instance_t *h)
{
    (void)id; (void)ctx;
    assert(!handlers[base]);
    if (acquire()) return ESP_FAIL;
    handlers[base] = handler;
    *h = &handlers[base];
    return ESP_OK;
}
int esp_event_handler_instance_unregister(esp_event_base_t base, int id, esp_event_handler_instance_t h)
{
    (void)id;
    assert(h == &handlers[base] && handlers[base]);
    handlers[base] = NULL;
    return release();
}
int esp_event_post(esp_event_base_t base, int id, void *data, size_t size, int ticks)
{
    assert(!size && !ticks && handlers[base]);
    handlers[base](NULL, base, id, data);
    return ESP_OK;
}
int esp_timer_create(const esp_timer_create_args_t *cfg, esp_timer_handle_t *timer)
{
    if (acquire()) return ESP_FAIL;
    tick = cfg->callback;
    *timer = &tick;
    return ESP_OK;
}
int esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t interval)
{
    assert(timer == &tick && interval >= 1000000);
    ready = attempt() == ESP_OK;
    return ready ? ESP_OK : ESP_FAIL;
}
int esp_timer_delete(esp_timer_handle_t timer) { assert(timer == &tick); return release(); }

int main(int argc, char **argv)
{
    assert(argc == 2);
    failed_step = atoi(argv[1]);
    app_link_start();
    assert(!app_link_online());
    assert(loaded==sync_started);
    assert(sync_started==(failed_step==1 ? 0u : 1u));
    if (failed_step && !ready) {
        assert(step == failed_step && !ready && !acquired && !connects && !wifi_up);
        return 0;
    }
    assert(ready && tick && connects == 1);
    if (failed_step) assert(!key);
    app_link_start();
    assert(connects == 1);
    handlers[IP_EVENT](NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, NULL);
    assert(synced == 1 && !app_link_online());
    clock_s = 1800000000;
    assert(app_link_online());
    playback_power();
    tick(NULL);
    assert(connects == 1);
    handlers[WIFI_EVENT](NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
    assert(!app_link_online());
    tick(NULL);
    assert(connects == 2);
    for (int i = 0; i < 12; i++) tick(NULL);
    assert(dropped && connects >= 3);
    handlers[IP_EVENT](NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, NULL);
    assert(app_link_online() && synced == 2);
    handlers[IP_EVENT](NULL, IP_EVENT, IP_EVENT_STA_LOST_IP, NULL);
    assert(!app_link_online());
    return 0;
}
void thumbnails_start(void) {}
void captions_start(void) {}
