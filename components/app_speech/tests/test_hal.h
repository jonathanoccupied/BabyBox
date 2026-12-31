#pragma once

#include <stddef.h>
#include <stdint.h>

typedef int esp_err_t;
typedef void *esp_codec_dev_handle_t;
typedef struct {
    int sample_rate;
    int bits_per_sample;
    int channel;
} esp_codec_dev_sample_info_t;
typedef struct {
    size_t size;
} esp_partition_t;
typedef int esp_partition_mmap_handle_t;
enum {
    ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_INVALID_ARG = 1, ESP_ERR_INVALID_STATE,
    ESP_ERR_NO_MEM, ESP_ERR_NOT_FOUND, ESP_ERR_INVALID_SIZE, ESP_CODEC_DEV_OK = 0,
    ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, ESP_PARTITION_MMAP_DATA,
    MALLOC_CAP_SPIRAM, MALLOC_CAP_INTERNAL, MALLOC_CAP_8BIT, pdPASS = 1
};

#define ESP_LOGE(tag, ...) ((void)(tag))
#define ESP_LOGW(tag, ...) ((void)(tag))
#define ESP_LOGI(tag, ...) ((void)(tag))
#define pdMS_TO_TICKS(ms) (ms)

void *heap_caps_aligned_calloc(size_t alignment, size_t n, size_t size, unsigned flags);
void *bsp_audio_codec_microphone_init(void);
int esp_codec_dev_open(void *mic, esp_codec_dev_sample_info_t *format);
int esp_codec_dev_set_in_gain(void *mic, float gain);
int esp_codec_dev_read(void *mic, void *data, int len);
int esp_codec_dev_close(void *mic);
void vTaskDelay(int ms);
typedef uint32_t TickType_t;
TickType_t xTaskGetTickCount(void);
typedef void *TaskHandle_t;
enum { pdTRUE = 1, portMAX_DELAY = 0xffff };
int xTaskCreatePinnedToCore(void (*work)(void *), const char *, int, void *, int, TaskHandle_t *, int);
unsigned xTaskNotifyGive(TaskHandle_t worker);
unsigned ulTaskNotifyTake(int clear, int ticks);

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name);
int esp_partition_mmap(const esp_partition_t *, size_t, size_t, int, const void **, int *);
void esp_partition_munmap(int handle);
