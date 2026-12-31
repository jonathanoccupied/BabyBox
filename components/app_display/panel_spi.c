// SPDX-License-Identifier: Apache-2.0
#include "sdkconfig.h"
#include "esp_lcd_io_spi.h"
#include "bsp/esp_mosaico.h"

// The BSP creates its SPI panel internally and exposes no queue-depth knob.
// Link-time wrapping keeps this policy in the app and uses the SDK's public ABI.
extern __typeof__(esp_lcd_new_panel_io_spi) __real_esp_lcd_new_panel_io_spi;
extern __typeof__(esp_lcd_new_panel_io_spi) __wrap_esp_lcd_new_panel_io_spi;

enum { COLOR_QUEUE_LIMIT = 2 };

esp_err_t __wrap_esp_lcd_new_panel_io_spi(esp_lcd_spi_bus_handle_t bus,
                                          const esp_lcd_panel_io_spi_config_t *config,
                                          esp_lcd_panel_io_handle_t *out)
{
    if (!config || bus != BSP_LCD_SPI_HOST || config->cs_gpio_num != BSP_LCD_CS ||
        !config->flags.quad_mode || config->lcd_cmd_bits != 32 || config->lcd_param_bits != 8) {
        return __real_esp_lcd_new_panel_io_spi(bus, config, out);
    }
    esp_lcd_panel_io_spi_config_t panel = *config;
#if APP_DISPLAY_PSRAM_DMA_DIRECT && CONFIG_SOC_PSRAM_DMA_CAPABLE && CONFIG_SPIRAM
    // Queue the aligned PSRAM rows in place. Retain the BSP queue depth so
    // the wire can keep draining through a JPEG or radio interrupt.
    panel.flags.psram_dma_direct = true;
#else
    // With internal staging, every queued transfer can retain an 8 KiB buffer.
    if (panel.trans_queue_depth > COLOR_QUEUE_LIMIT) panel.trans_queue_depth = COLOR_QUEUE_LIMIT;
#endif
    return __real_esp_lcd_new_panel_io_spi(bus, &panel, out);
}
