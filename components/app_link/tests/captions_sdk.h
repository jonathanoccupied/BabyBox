// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void *TaskHandle_t;
typedef pthread_mutex_t portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED PTHREAD_MUTEX_INITIALIZER
static inline void portENTER_CRITICAL(portMUX_TYPE *lock) { assert(!pthread_mutex_lock(lock)); }
static inline void portEXIT_CRITICAL(portMUX_TYPE *lock) { assert(!pthread_mutex_unlock(lock)); }
#define pdPASS 1
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
#define MALLOC_CAP_SPIRAM 1u
#define MALLOC_CAP_8BIT 2u
#define ESP_LOGW(tag,fmt,...) ((void)0)
int64_t esp_timer_get_time(void);
void *heap_caps_malloc(size_t size,unsigned caps);
void heap_caps_free(void *ptr);
int xTaskCreateWithCaps(void (*fn)(void *),const char *name,unsigned stack,void *arg,
                        unsigned priority,TaskHandle_t *handle,unsigned caps);
int xTaskNotifyGive(TaskHandle_t handle);
unsigned ulTaskNotifyTake(int all,unsigned delay);
static inline void mbedtls_platform_zeroize(void *ptr,size_t n) { memset(ptr,0,n); }
