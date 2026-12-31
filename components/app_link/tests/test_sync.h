// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <pthread.h>

typedef pthread_mutex_t *SemaphoreHandle_t;
typedef void *TaskHandle_t;
typedef unsigned TickType_t;
void vTaskSuspend(TaskHandle_t task);
void vTaskDeleteWithCaps(TaskHandle_t task);
#define pdPASS 1
#define pdTRUE 1
#define pdMS_TO_TICKS(n) (n)
#define portMAX_DELAY 9999999
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
void mock_sync_info(const char *tag, const char *message, ...);
#define ESP_LOGI(...) mock_sync_info(__VA_ARGS__)
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define xSemaphoreTake(mutex,wait) (pthread_mutex_lock(mutex)==0)
#define xSemaphoreGive(mutex) (pthread_mutex_unlock(mutex)==0)
#define vSemaphoreDelete(mutex) ((void)(mutex))

SemaphoreHandle_t xSemaphoreCreateMutex(void);
int xTaskCreateWithCaps(void (*fn)(void *), const char *, int, void *, unsigned, void *, unsigned);
void vTaskDelay(unsigned ms);
size_t heap_caps_get_free_size(unsigned caps);
size_t heap_caps_get_largest_free_block(unsigned caps);
void *heap_caps_malloc(size_t bytes, unsigned caps);
void heap_caps_free(void *ptr);
