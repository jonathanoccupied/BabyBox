#pragma once

#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

typedef int esp_err_t;
typedef unsigned TickType_t;
typedef pthread_mutex_t *SemaphoreHandle_t;
typedef void *QueueHandle_t;
typedef void *jpeg_decoder_handle_t;
typedef void *esp_codec_dev_handle_t;
typedef struct { int sample_rate, bits_per_sample, channel; } esp_codec_dev_sample_info_t;
typedef struct { size_t size; bool encrypted; } esp_partition_t;
typedef struct { int buffer_direction; } jpeg_decode_memory_alloc_cfg_t;
typedef struct { int intr_priority, timeout_ms; } jpeg_decode_engine_cfg_t;
typedef struct { int output_format, rgb_order, conv_std; } jpeg_decode_cfg_t;
typedef struct { unsigned width, height, sample_method; } jpeg_decode_picture_info_t;

enum {
    ESP_OK, ESP_FAIL, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_NO_MEM, ESP_ERR_NOT_FOUND,
    ESP_ERR_INVALID_SIZE, ESP_ERR_NOT_SUPPORTED, MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT,
    ESP_PARTITION_TYPE_DATA, pdPASS = 1, pdTRUE = 1, portMAX_DELAY = 999,
    ESP_CODEC_DEV_OK = 0, JPEG_DEC_ALLOC_INPUT_BUFFER, JPEG_DEC_ALLOC_OUTPUT_BUFFER,
    JPEG_DECODE_OUT_FORMAT_RGB565, JPEG_DEC_RGB_ELEMENT_ORDER_RGB, JPEG_YUV_RGB_CONV_STD_BT601,
    JPEG_DOWN_SAMPLING_YUV420, JPEG_DOWN_SAMPLING_YUV422, JPEG_DOWN_SAMPLING_YUV444,
};

#define pdMS_TO_TICKS(x) (x)
void media_info_log(const char *tag, const char *fmt, ...) __attribute__((format(printf,2,3)));
int64_t esp_timer_get_time(void);
#define ESP_LOGI(tag, ...) media_info_log(tag,__VA_ARGS__)
#define ESP_LOGE(tag, ...) ((void)(tag))
#define heap_caps_free free
#define heap_caps_malloc(n, caps) malloc(n)
#define vQueueDelete(q) ((void)q)
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    SemaphoreHandle_t lock = malloc(sizeof *lock);
    assert(lock && !pthread_mutex_init(lock, NULL));
    return lock;
}
static inline void vSemaphoreDelete(SemaphoreHandle_t lock)
{
    assert(!pthread_mutex_destroy(lock));
    free(lock);
}
static inline int xSemaphoreTake(SemaphoreHandle_t lock, unsigned timeout)
{
    return !(timeout ? pthread_mutex_lock(lock) : pthread_mutex_trylock(lock));
}
static inline void xSemaphoreGive(SemaphoreHandle_t lock)
{
    assert(!pthread_mutex_unlock(lock));
}
void *bsp_audio_codec_speaker_init(void);
int esp_codec_dev_open(void *, const esp_codec_dev_sample_info_t *);
int esp_codec_dev_set_out_vol(void *, int);
#define esp_codec_dev_close(s) ((void)(s), ESP_OK)
#define jpeg_alloc_decoder_mem(n, config, size) ((void)(config), *(size)=(n), malloc(n))
int jpeg_new_decoder_engine(const jpeg_decode_engine_cfg_t *, jpeg_decoder_handle_t *);

int xTaskCreate(void (*worker)(void *), const char *, int, void *, int, void *);
QueueHandle_t xQueueCreate(unsigned depth, size_t size);
int xQueueOverwrite(QueueHandle_t queue, const void *item);
int xQueueSend(QueueHandle_t queue, const void *item, unsigned wait);
unsigned uxQueueMessagesWaiting(QueueHandle_t queue);
int xQueueReceive(QueueHandle_t queue, void *item, unsigned wait);
int esp_codec_dev_write(void *speaker, void *samples, int length);
const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name);
int esp_partition_read(const esp_partition_t *, size_t at, void *out, size_t size);
int esp_partition_write(const esp_partition_t *, size_t at, const void *data, size_t size);
int esp_partition_erase_range(const esp_partition_t *, size_t at, size_t size);
int jpeg_decoder_get_info(const uint8_t *, unsigned, jpeg_decode_picture_info_t *);
int jpeg_decoder_process(void *, const jpeg_decode_cfg_t *, const uint8_t *, unsigned, uint8_t *, unsigned, uint32_t *);
int jpeg_del_decoder_engine(jpeg_decoder_handle_t engine);

typedef unsigned esp_partition_mmap_handle_t;
enum { ESP_PARTITION_MMAP_DATA };
int esp_partition_mmap(const esp_partition_t *, size_t, size_t, int, const void **, esp_partition_mmap_handle_t *);
