// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#define CONFIG_IDF_TARGET_ESP32S31 1
#define CONFIG_SOC_PSRAM_DMA_CAPABLE 1
#define BSP_LCD_SPI_HOST 1
#define BSP_LCD_CS 50
typedef int esp_err_t;
typedef int esp_lcd_spi_bus_handle_t;
typedef void *esp_lcd_panel_io_handle_t;
typedef struct {
    int cs_gpio_num, dc_gpio_num, spi_mode;
    unsigned pclk_hz;
    size_t trans_queue_depth;
    bool (*on_color_trans_done)(void *);
    void *user_ctx;
    int lcd_cmd_bits, lcd_param_bits;
    unsigned cs_ena_pretrans, cs_ena_posttrans;
    struct {
        unsigned quad_mode:1, octal_mode:1, sio_mode:1, psram_dma_direct:1, lsb_first:1;
    } flags;
} esp_lcd_panel_io_spi_config_t;
esp_err_t esp_lcd_new_panel_io_spi(esp_lcd_spi_bus_handle_t bus,
    const esp_lcd_panel_io_spi_config_t *io_config, esp_lcd_panel_io_handle_t *ret_io);
