// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define pdPASS 1
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
typedef uint32_t TickType_t;
typedef struct semaphore *SemaphoreHandle_t;
typedef struct task *TaskHandle_t;
int64_t esp_timer_get_time(void);
void *heap_caps_malloc(size_t size, unsigned caps);
void heap_caps_free(void *memory);
SemaphoreHandle_t xSemaphoreCreateBinary(void);
int xSemaphoreTake(SemaphoreHandle_t sem, TickType_t ticks);
int xSemaphoreGive(SemaphoreHandle_t sem);
void vSemaphoreDelete(SemaphoreHandle_t sem);
int xTaskCreateWithCaps(void (*fn)(void *), const char *, unsigned, void *, unsigned, TaskHandle_t *, unsigned);
void vTaskDeleteWithCaps(TaskHandle_t task);
void vTaskSuspend(TaskHandle_t task);
void log_test(const char *tag, const char *format, ...) __attribute__((format(printf,2,3)));
#define ESP_LOGI log_test
#define ESP_LOGW log_test
