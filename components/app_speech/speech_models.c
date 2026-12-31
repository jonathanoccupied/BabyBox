// SPDX-License-Identifier: Apache-2.0
#include "speech_models.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "esp_partition.h"
#include "esp_wn_models.h"
#include "model_path.h"

#define MODEL_TAG "babybox_sr"

enum {
    COMMAND_TIMEOUT_MS = 8000,
    MAX_MODELS = 16,
    MAX_FILES = 16,
    MODEL_RECORD = SRMODEL_STRING_LENGTH + 4,
    FILE_RECORD = SRMODEL_STRING_LENGTH + 8,
};

struct speech_models {
    esp_partition_mmap_handle_t mapping;
    srmodel_list_t *list;
    const esp_wn_iface_t *wake;
    const esp_mn_iface_t *command;
    model_iface_data_t *wake_data;
    model_iface_data_t *command_data;
    bool owns_commands;
    size_t wake_samples;
    size_t command_samples;
};

static const struct {
    int id;
    const char *pinyin;
} vocabulary[] = {
    {APP_SPEECH_VIDEO, "kan shi pin"}, {APP_SPEECH_VIDEO, "kan dong hua pian"},
    {APP_SPEECH_VIDEO, "kan dian shi"}, {APP_SPEECH_VIDEO, "xiao huo che"},
    {APP_SPEECH_VIDEO, "kan xiao huo che"}, {APP_SPEECH_VIDEO, "wo yao kan shi pin"},
    {APP_SPEECH_VIDEO, "wo yao kan xiao huo che"}, {APP_SPEECH_VIDEO, "kan dong hua"},
    {APP_SPEECH_MUSIC, "ting ge"}, {APP_SPEECH_MUSIC, "ting yin yue"},
    {APP_SPEECH_MUSIC, "wo yao ting ge"}, {APP_SPEECH_MUSIC, "ting er ge"},
    {APP_SPEECH_MUSIC, "chang ge"}, {APP_SPEECH_MUSIC, "fang yin yue"},
    {APP_SPEECH_MUSIC, "wo xiang ting ge"}, {APP_SPEECH_MUSIC, "bo fang yin yue"},
    {APP_SPEECH_LISTEN, "ting lu yin"}, {APP_SPEECH_LISTEN, "ting liu yan"},
    {APP_SPEECH_LISTEN, "wo yao ting lu yin"}, {APP_SPEECH_LISTEN, "wo yao ting liu yan"},
    {APP_SPEECH_RECORD, "wo yao liu yan"}, {APP_SPEECH_RECORD, "liu yan"},
    {APP_SPEECH_RECORD, "wo yao lu yin"}, {APP_SPEECH_RECORD, "kai shi lu yin"},
    {APP_SPEECH_RECORD, "gei ma ma liu yan"}, {APP_SPEECH_RECORD, "gei ba ba liu yan"},
    {APP_SPEECH_PAUSE, "zan ting"}, {APP_SPEECH_PAUSE, "ting yi xia"},
    {APP_SPEECH_PAUSE, "ting xia lai"}, {APP_SPEECH_PAUSE, "shuo wan le"},
    {APP_SPEECH_RESUME, "ji xu"}, {APP_SPEECH_RESUME, "ji xu bo fang"},
    {APP_SPEECH_RESUME, "ji xu ting"}, {APP_SPEECH_RESUME, "ji xu kan"},
    {APP_SPEECH_NEXT, "xia yi shou"}, {APP_SPEECH_NEXT, "xia yi ge"},
    {APP_SPEECH_NEXT, "huan yi ge"}, {APP_SPEECH_NEXT, "huan yi shou"},
    {APP_SPEECH_PREV, "shang yi shou"}, {APP_SPEECH_PREV, "shang yi ge"},
    {APP_SPEECH_HOME, "hui jia"}, {APP_SPEECH_HOME, "fan hui"},
    {APP_SPEECH_HOME, "bu ting le"}, {APP_SPEECH_HOME, "bu kan le"},
    {APP_SPEECH_HOME, "bu wan le"}, {APP_SPEECH_HOME, "hui shou ye"},
    {APP_SPEECH_REPEAT, "zai lai yi bian"}, {APP_SPEECH_REPEAT, "chong ting"},
    {APP_SPEECH_REPEAT, "zai ting yi bian"}, {APP_SPEECH_REPEAT, "zai kan yi bian"},
};

static uint32_t read_u32(const uint8_t *data)
{
    uint32_t value;
    memcpy(&value, data, sizeof(value)); // S31 and ESP-SR resources use little endian.
    return value;
}

/* ESP-SR's loader accepts an unbounded pointer. Check the packed directory and
 * file ranges before handing it an absent, erased or incomplete model image. */
static bool valid_image(const uint8_t *data, size_t size)
{
    if (size < 4 || !read_u32(data) || read_u32(data) > MAX_MODELS) {
        return false;
    }
    size_t pos = 4;
    size_t first_file = size;
    for (uint32_t i = 0; i < read_u32(data); ++i) {
        if (size - pos < MODEL_RECORD || !memchr(data + pos, 0, SRMODEL_STRING_LENGTH)) {
            return false;
        }
        pos += MODEL_RECORD;
        uint32_t files = read_u32(data + pos - 4);
        if (!files || files > MAX_FILES || files > (size - pos) / FILE_RECORD) {
            return false;
        }
        for (uint32_t j = 0; j < files; ++j) {
            if (!memchr(data + pos, 0, SRMODEL_STRING_LENGTH)) {
                return false;
            }
            pos += FILE_RECORD;
            size_t start = read_u32(data + pos - 8);
            size_t length = read_u32(data + pos - 4);
            if (start > size || !length || length > size - start) {
                return false;
            }
            if (start < first_file) {
                first_file = start;
            }
        }
    }
    return pos <= first_file;
}

static bool register_phrases(speech_models_t *models)
{
    if (esp_mn_commands_alloc(models->command, models->command_data) != ESP_OK) {
        return false;
    }
    models->owns_commands = true;
    for (size_t i = 0; i < sizeof(vocabulary) / sizeof(vocabulary[0]); ++i) {
        if (esp_mn_commands_add(vocabulary[i].id, vocabulary[i].pinyin) != ESP_OK) {
            ESP_LOGE(MODEL_TAG, "Cannot register phrase %u", (unsigned)i);
            return false;
        }
    }
    return !esp_mn_commands_update();
}

static bool init_engines(speech_models_t *models)
{
    char *wake = esp_srmodel_filter(models->list, ESP_WN_PREFIX, "xiaotexiaote");
    char *command = esp_srmodel_filter(models->list, ESP_MN_PREFIX, ESP_MN_CHINESE);
    if (!wake || !command) {
        return false;
    }
    models->wake = esp_wn_handle_from_name(wake);
    models->command = esp_mn_handle_from_name(command);
    if (!models->wake || !models->command) {
        return false;
    }
    models->wake_data = models->wake->create(wake, DET_MODE_95);
    models->command_data = models->command->create(command, COMMAND_TIMEOUT_MS);
    if (!models->wake_data || !models->command_data) {
        return false;
    }
    // Softer voices missed the default S31 threshold in acoustic testing.
    const float wake_threshold = .47f;
    if (!models->wake->set_det_threshold ||
        !models->wake->set_det_threshold(models->wake_data, wake_threshold, 1)) {
        ESP_LOGW(MODEL_TAG, "Using WakeNet default threshold");
    }
    models->wake_samples = models->wake->get_samp_chunksize(models->wake_data);
    models->command_samples = models->command->get_samp_chunksize(models->command_data);
    if (models->wake->get_samp_rate(models->wake_data) != SPEECH_RATE ||
        models->command->get_samp_rate(models->command_data) != SPEECH_RATE ||
        !models->wake_samples || models->wake_samples > SPEECH_CAPACITY ||
        !models->command_samples || models->command_samples > SPEECH_CAPACITY) {
        return false;
    }
    if (!register_phrases(models)) {
        return false;
    }
    ESP_LOGI(MODEL_TAG, "Ready %s %s, %u phrases", wake, command,
             (unsigned)(sizeof(vocabulary) / sizeof(vocabulary[0])));
    return true;
}

static void release_engines(speech_models_t *models)
{
    if (models->owns_commands && esp_mn_commands_free() != ESP_OK) {
        ESP_LOGW(MODEL_TAG, "Command cleanup failed");
    }
    if (models->command_data) {
        models->command->destroy(models->command_data);
    }
    if (models->wake_data) {
        models->wake->destroy(models->wake_data);
    }
    if (models->list) {
        esp_srmodel_deinit(models->list);
    }
    esp_partition_munmap(models->mapping);
    free(models);
}

speech_models_t *speech_models_open(void)
{
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model");
    if (!part) {
        return NULL;
    }
    speech_models_t *models = calloc(1, sizeof(*models));
    if (!models) {
        return NULL;
    }
    const void *image;
    if (esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA,
                           &image, &models->mapping) != ESP_OK) {
        free(models);
        return NULL;
    }
    if (valid_image(image, part->size)) {
        models->list = srmodel_load(image);
        if (models->list && init_engines(models)) {
            return models;
        }
    }
    release_engines(models);
    return NULL;
}

void speech_models_reset(speech_models_t *models, int mode)
{
    // Keep WakeNet streaming. ESP-SR 2.6.2 on S31 with WakeNet9
    // faults in dl_convq_queue_bzero on clean() before the first detection.
    if (models && mode == APP_SPEECH_COMMAND) {
        models->command->clean(models->command_data);
    }
}

size_t speech_models_samples(const speech_models_t *models, int mode)
{
    if (models && mode == APP_SPEECH_PASSIVE) {
        return models->wake_samples;
    }
    if (models && mode == APP_SPEECH_COMMAND) {
        return models->command_samples;
    }
    return SPEECH_BLOCK;
}

int speech_models_detect(speech_models_t *models, int mode, int16_t *input)
{
    if (!models) {
        return mode == APP_SPEECH_COMMAND ? APP_SPEECH_TIMEOUT : 0;
    }
    if (mode == APP_SPEECH_PASSIVE) {
        wakenet_state_t status = models->wake->detect(models->wake_data, input);
        return status == WAKENET_DETECTED ? APP_SPEECH_WAKE : 0;
    }
    esp_mn_state_t status = models->command->detect(models->command_data, input);
    if (status == ESP_MN_STATE_DETECTING) {
        return 0;
    }
    if (status == ESP_MN_STATE_DETECTED) {
        esp_mn_results_t *match = models->command->get_results(models->command_data);
        if (match && match->num > 0 && match->command_id[0] >= APP_SPEECH_VIDEO &&
            match->command_id[0] <= APP_SPEECH_REPEAT) {
            return match->command_id[0];
        }
    }
    return APP_SPEECH_TIMEOUT;
}
