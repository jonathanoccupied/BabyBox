// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include "key.h"

#define ESP_ERR_INVALID_STATE 11
#define ESP_FAIL -1
#define ESP_LOG_WARN 2
#undef ESP_LOGI
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define WIFI_EVENT 1
#define IP_EVENT 2
#define WIFI_EVENT_STA_DISCONNECTED 10
#define IP_EVENT_STA_GOT_IP 20
#define IP_EVENT_STA_LOST_IP 21
#define ESP_EVENT_ANY_ID -1
#define WIFI_MODE_STA 1
#define WIFI_STORAGE_RAM 1
#define WIFI_IF_STA 1
#define MALLOC_CAP_8BIT 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_INTERNAL 4
#define ESP_NETIF_DEFAULT_WIFI_STA() { 0 }
#define WIFI_INIT_CONFIG_DEFAULT() { .nvs_enable=true }
#define ESP_NETIF_SNTP_DEFAULT_CONFIG(name) { .start=true, .wait_for_sync=true }
#define ESP_EVENT_DEFINE_BASE(name) const esp_event_base_t name = 3
#define pdPASS 1
typedef struct { char ssid[33], password[65]; } app_config_wifi_t;
typedef struct { struct { uint8_t ssid[32], password[64]; } sta; } wifi_config_t;
typedef struct { bool nvs_enable; } wifi_init_config_t;
typedef struct { bool start, wait_for_sync; } esp_sntp_config_t;
typedef int esp_netif_config_t;
typedef int esp_netif_t;
typedef int esp_event_base_t;
typedef void *esp_event_handler_instance_t;
typedef void (*handler_t)(void *, esp_event_base_t, int32_t, void *);
typedef void *esp_timer_handle_t;
typedef struct { void (*callback)(void *); const char *name; bool skip_unhandled_events; } esp_timer_create_args_t;
void esp_log_level_set(const char *name, int level);
int xTaskCreate(void (*run)(void *), const char *name, unsigned stack, void *ctx, int pri, void *ret);
void vTaskDelete(void *task);
void *heap_caps_calloc_prefer(size_t n, size_t bytes, size_t caps, ...);
#define heap_caps_free free
int app_config_load_wifi(app_config_wifi_t *wifi);
int esp_netif_init(void);
int esp_event_loop_create_default(void);
esp_netif_t *esp_netif_new(esp_netif_config_t *cfg);
int esp_netif_attach_wifi_station(esp_netif_t *station);
int esp_wifi_set_default_wifi_sta_handlers(void);
void esp_netif_destroy_default_wifi(esp_netif_t *station);
int esp_wifi_init(wifi_init_config_t *cfg);
int esp_wifi_set_storage(int storage);
int esp_wifi_set_mode(int mode);
typedef enum { WIFI_PS_NONE, WIFI_PS_MIN_MODEM, WIFI_PS_MAX_MODEM } wifi_ps_type_t;
int esp_wifi_get_ps(wifi_ps_type_t *mode);
int esp_wifi_set_ps(wifi_ps_type_t mode);
int esp_wifi_set_config(int iface, wifi_config_t *config);
int esp_wifi_start(void);
int esp_wifi_connect(void);
int esp_wifi_disconnect(void);
int esp_wifi_stop(void);
int esp_wifi_deinit(void);
int esp_netif_sntp_init(esp_sntp_config_t *cfg);
int esp_netif_sntp_start(void);
void esp_netif_sntp_deinit(void);
int esp_event_handler_instance_register(esp_event_base_t base, int id, handler_t handler,
                                        void *ctx, esp_event_handler_instance_t *h);
int esp_event_handler_instance_unregister(esp_event_base_t base, int id, esp_event_handler_instance_t h);
int esp_event_post(esp_event_base_t base, int id, void *data, size_t size, int ticks);
int esp_timer_create(const esp_timer_create_args_t *cfg, esp_timer_handle_t *timer);
int esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t interval);
int esp_timer_delete(esp_timer_handle_t timer);
time_t fake_time(time_t *t);
#define time fake_time

#define pdMS_TO_TICKS(ms) (ms)
void vTaskDelay(unsigned ticks);
