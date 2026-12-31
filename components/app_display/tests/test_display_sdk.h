// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
typedef int esp_err_t, bsp_display_config_t;
typedef void *esp_lcd_touch_handle_t, *esp_lcd_panel_handle_t;
enum { ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE,
       BSP_LCD_TE=5, BSP_LCD_PIXEL_CLOCK_HZ=40000000, BSP_LCD_DATA_WIDTH=4,
       BSP_LCD_ROTATION_DEFAULT=0, ESP_DISPLAY_PRESENT_MODE_AUTO=0,
       ESP_DISPLAY_PRESENT_PANEL_IO, ESP_DISPLAY_PRESENT_PIXEL_FORMAT_RGB565,
       ESP_DISPLAY_PRESENT_ROTATE_0, BSP_LCD_H_RES=480, BSP_LCD_V_RES=480 };
#define CONFIG_BSP_CO5300_ENABLE_TE 1
#define BSP_DISPLAY_DEFAULT_CONFIG() 0
#define ESP_GSP_ESP_LCD_CONFIG_INIT() ((esp_gsp_esp_lcd_config_t){0})
#define ESP_RETURN_ON_FALSE(check,err,...) do { if (!(check)) return err; } while(0)
#define ESP_RETURN_ON_ERROR(call,...) do { int e=(call); if (e) return e; } while(0)
#define ESP_LOGI(tag,fmt,w,h,mode,pin) ((void)(tag),(void)(mode),(void)(pin))
#define ESP_LOGW(...) ((void)0)
typedef struct {
    struct {
        void *panel,*io;
        int panel_type,input_pixel_format,rotation;
        bool swap_bytes,te_enabled;
        struct { int gpio_num,bus_freq_hz,data_lines; } te_sync;
    } hw;
    struct { int mode; } fb;
    struct { int lines,buffers,te_compose_buffers; } drawbuf;
} esp_display_present_target_config_t;
typedef struct { int x_pixels,width_pixels; } esp_display_present_render_alignment_t;
typedef struct {
    bool perf_log;
    int task_priority;
    void *touch;
    esp_display_present_target_config_t display;
    esp_display_present_render_alignment_t render_alignment;
} esp_gsp_esp_lcd_config_t;
static inline int bsp_display_new(const int *cfg, void **out) { (void)cfg; *out=(void*)1; return ESP_OK; }
static inline void *bsp_display_get_panel_io(void) { return (void*)1; }
static inline int bsp_touch_new(int rotation,void **out) { (void)rotation; *out=(void*)2; return ESP_OK; }
