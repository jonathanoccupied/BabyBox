#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef void *esp_gsp_handle_t;
typedef int esp_gsp_err_t;
enum { ESP_GSP_OK,ESP_GSP_ERR_INVALID_ARG,ESP_GSP_ERR_NO_MEM,ESP_GSP_CANVAS_PIXEL_RGB565 };
typedef struct { void *pixels; int stride_bytes,x,y,width,height,pixel_format; } esp_gsp_canvas_surface_t;
typedef void (*tick_cb_t)(esp_gsp_handle_t,void *);
typedef void (*touch_cb_t)(esp_gsp_handle_t,int32_t,int32_t,bool,void *);
typedef void (*draw_cb_t)(const esp_gsp_canvas_surface_t *,void *);
int esp_gsp_set_visible(void *,uint16_t,bool);
int esp_gsp_set_pointer_observer(void *,touch_cb_t,void *);
int esp_gsp_canvas_set_draw_cb(void *,uint16_t,draw_cb_t,void *);
int esp_gsp_canvas_invalidate(void *,uint16_t);
int esp_gsp_canvas_stop(void *,uint16_t);
void *esp_gsp_timer_create(void *,unsigned,tick_cb_t,void *);
int esp_gsp_timer_delete(void *,void *);
