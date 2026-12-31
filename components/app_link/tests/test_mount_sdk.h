#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

typedef int esp_err_t;
typedef void *spi_device_handle_t;
typedef struct esp_partition_t esp_partition_t;
#define SPI_DEVICE_HALFDUPLEX (1 << 4)
#define ESP_OK 0
#define ESP_FAIL (-1)
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_SUPPORTED 0x106
#define CONFIG_VFS_SUPPORT_DIR 1
#define CONFIG_LITTLEFS_CACHE_SIZE 2048
#define CONFIG_LITTLEFS_LOOKAHEAD_SIZE 8192
#define CONFIG_LITTLEFS_BLOCK_CYCLES 512
#define CONFIG_LITTLEFS_ASSERTS 1
#define CONFIG_LITTLEFS_MALLOC_STRATEGY_SPIRAM_PREFER 1
#define MALLOC_CAP_DEFAULT 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_SPIRAM 4
void *heap_caps_malloc_prefer(size_t bytes, size_t num, ...);
void *heap_caps_malloc(size_t bytes, unsigned caps);
size_t heap_caps_get_free_size(unsigned caps);
#define ESP_LOGD(tag, ...) ((void)(tag))
#define ESP_LOGI(tag, ...) ((void)(tag))
#define ESP_LOGW(tag, ...) ((void)(tag))
#define ESP_LOGE(tag, ...) ((void)(tag))

int test_mount_stat(const char *path, struct stat *info);
#define stat(path, info) test_mount_stat(path, info)
