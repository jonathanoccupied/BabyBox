// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stddef.h>
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
size_t heap_caps_get_free_size(unsigned flags);
void *heap_caps_realloc(void *p, size_t bytes, unsigned flags);
void *heap_caps_malloc(size_t bytes, unsigned flags);
void heap_caps_free(void *p);
void esp_fill_random(void *p, size_t n);
