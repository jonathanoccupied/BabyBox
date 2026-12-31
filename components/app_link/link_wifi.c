// SPDX-License-Identifier: Apache-2.0
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include "app_config.h"
#include "app_link.h"
#include "link_internal.h"
#include "media_sync.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/platform_util.h"

#define TAG "xiaote_link"
enum {
    POLL_US = 5000000,
    JOIN_TICKS = 6,
    START_STACK = 6144,
    START_PRIORITY = 4,
    STARTUP_DELAY_MS = 2400,
    EARLIEST_CLOCK = 1704067200, // January 2024. TLS enforces actual certificate dates.
};
static ESP_EVENT_DEFINE_BASE(XIAOTE_POLL);

typedef struct {
    app_config_wifi_t credentials;
    wifi_init_config_t init;
    wifi_config_t config;
} setup_t;

// Wi-Fi and SNTP belong to this component for the application's lifetime.
// The default event loop serializes all mutable state after setup.
static struct {
    atomic_bool started, has_ip;
    esp_netif_t *station;
    esp_timer_handle_t timer;
    esp_event_handler_instance_t wifi_event, ip_event, poll_event;
    bool initialized, running, sntp;
    unsigned waiting;
} link_state;

bool app_link_connected(void)
{
    return atomic_load(&link_state.has_ip);
}

bool app_link_online(void)
{
    return atomic_load(&link_state.has_ip) && time(NULL) >= EARLIEST_CLOCK;
}

void link_wifi_stream(bool active)
{
    // The single media worker owns the saved mode, including close and fallback.
    // A failed restore remains pending for the next close.
    static wifi_ps_type_t saved = WIFI_PS_NONE;
    if (active && saved == WIFI_PS_NONE) {
        wifi_ps_type_t mode;
        if (esp_wifi_get_ps(&mode) != ESP_OK) {
            ESP_LOGW(TAG, "Cannot read Wi-Fi power save");
        } else if (mode != WIFI_PS_NONE) {
            if (esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK) saved = mode;
            else ESP_LOGW(TAG, "Cannot suspend Wi-Fi power save");
        }
    } else if (!active && saved != WIFI_PS_NONE) {
        if (esp_wifi_set_ps(saved) == ESP_OK) saved = WIFI_PS_NONE;
        else ESP_LOGW(TAG, "Cannot restore Wi-Fi power save");
    }
}

static void poll(void *arg)
{
    (void)arg;
    // Keep the timer task nonblocking. A full event queue delays this poll by one period.
    if (!atomic_load(&link_state.has_ip) &&
        esp_event_post(XIAOTE_POLL, 0, NULL, 0, 0) != ESP_OK) {
        ESP_LOGW(TAG, "Connection poll deferred");
    }
}

static void join(void)
{
    if (atomic_load(&link_state.has_ip)) return;
    if (link_state.waiting) {
        if (!--link_state.waiting && esp_wifi_disconnect() != ESP_OK) {
            ESP_LOGW(TAG, "Station reset failed");
        }
        return;
    }
    if (esp_wifi_connect() == ESP_OK) link_state.waiting = JOIN_TICKS;
    else ESP_LOGW(TAG, "Station join deferred");
}

static void event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    if (base == XIAOTE_POLL) {
        join();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        link_state.waiting = 0;
        if (esp_netif_sntp_start() != ESP_OK) {
            ESP_LOGW(TAG, "Clock sync unavailable, retrying");
            link_state.waiting = 1;
            return;
        }
        atomic_store(&link_state.has_ip, true);
        ESP_LOGI(TAG, "Station connected");
    } else if (base == WIFI_EVENT || (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP)) {
        atomic_store(&link_state.has_ip, false);
        link_state.waiting = base == IP_EVENT ? 1 : 0;
    }
}

static void check_cleanup(esp_err_t err)
{
    if (err != ESP_OK) ESP_LOGW(TAG, "Startup rollback failed (%d)", (int)err);
}

static void rollback(void)
{
    if (link_state.timer) check_cleanup(esp_timer_delete(link_state.timer));
    if (link_state.poll_event) check_cleanup(esp_event_handler_instance_unregister(
        XIAOTE_POLL, 0, link_state.poll_event));
    if (link_state.ip_event) check_cleanup(esp_event_handler_instance_unregister(
        IP_EVENT, ESP_EVENT_ANY_ID, link_state.ip_event));
    if (link_state.wifi_event) check_cleanup(esp_event_handler_instance_unregister(
        WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, link_state.wifi_event));
    if (link_state.sntp) esp_netif_sntp_deinit();
    if (link_state.running) check_cleanup(esp_wifi_stop());
    if (link_state.initialized) check_cleanup(esp_wifi_deinit());
    if (link_state.station) esp_netif_destroy_default_wifi(link_state.station);
}

static bool start_station(setup_t *s)
{
    if (app_config_load_wifi(&s->credentials) != ESP_OK) {
        ESP_LOGW(TAG, "No saved station configuration");
        return false;
    }
    memcpy(s->config.sta.ssid, s->credentials.ssid, sizeof(s->config.sta.ssid));
    memcpy(s->config.sta.password, s->credentials.password, sizeof(s->config.sta.password));
    if (esp_netif_init() != ESP_OK) return false;
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return false;
    esp_netif_config_t netif = ESP_NETIF_DEFAULT_WIFI_STA();
    link_state.station = esp_netif_new(&netif);
    if (!link_state.station || esp_netif_attach_wifi_station(link_state.station) != ESP_OK ||
        esp_wifi_set_default_wifi_sta_handlers() != ESP_OK) return false;
    s->init = (wifi_init_config_t)WIFI_INIT_CONFIG_DEFAULT();
    s->init.nvs_enable = false;
    if (esp_wifi_init(&s->init) != ESP_OK) return false;
    link_state.initialized = true;
    if (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
        esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_STA, &s->config) != ESP_OK ||
        esp_wifi_start() != ESP_OK) return false;
    link_state.running = true;
    return true;
}

static bool start_events(void)
{
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    cfg.start = false;
    cfg.wait_for_sync = false;
    if (esp_netif_sntp_init(&cfg) != ESP_OK) return false;
    link_state.sntp = true;
    const esp_timer_create_args_t timer = {
        .callback = poll, .name = "studio_poll", .skip_unhandled_events = true,
    };
    return esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, event,
                                              NULL, &link_state.wifi_event) == ESP_OK &&
           esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID, event, NULL,
                                               &link_state.ip_event) == ESP_OK &&
           esp_event_handler_instance_register(XIAOTE_POLL, 0, event, NULL,
                                               &link_state.poll_event) == ESP_OK &&
           esp_timer_create(&timer, &link_state.timer) == ESP_OK &&
           esp_timer_start_periodic(link_state.timer, POLL_US) == ESP_OK;
}

static void start(void *arg)
{
    (void)arg;
    // Wait for app_main stack reclamation and initial model load before reserving
    // contiguous RX DMA buffers. The toy is already usable via touch.
    vTaskDelay(pdMS_TO_TICKS(STARTUP_DELAY_MS));
    // The IDF HTTP client's debug output includes raw outgoing headers.
    esp_log_level_set("HTTP_CLIENT", ESP_LOG_WARN);
    setup_t *s = heap_caps_calloc_prefer(1, sizeof(*s), 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    bool ok = s && start_station(s);
    if (s) {
        mbedtls_platform_zeroize(s, sizeof(*s));
        heap_caps_free(s);
    }
    // Even without Wi-Fi, an existing key identifies private cached recordings.
    if (!link_prepare_key(ok)) ESP_LOGW(TAG,"Media pairing unavailable");
    if (ok && start_events()) {
        poll(NULL);
    } else {
        ESP_LOGW(TAG, "Studio unavailable, remaining offline");
        rollback();
    }
    // Local recordings also need the verified volume when Studio is absent.
    media_sync_start();
#ifdef XT_STUDIO
    thumbnails_start();
    captions_start();
#endif
    vTaskDelete(NULL);
}

void app_link_start(void)
{
    if (atomic_exchange(&link_state.started, true)) return;
    // NVS may write flash. Keep startup on an internal stack, reclaimed after setup.
    if (xTaskCreate(start, "studio_start", START_STACK, NULL, START_PRIORITY, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Cannot allocate startup task");
    }
}
