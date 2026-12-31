// SPDX-License-Identifier: Apache-2.0
#include "test_panel_sdk.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern __typeof__(esp_lcd_new_panel_io_spi) __wrap_esp_lcd_new_panel_io_spi;
static const esp_lcd_panel_io_spi_config_t *original;
static int expected_bus, calls;
static bool adjust;
static void *output;

esp_err_t __real_esp_lcd_new_panel_io_spi(int bus, const esp_lcd_panel_io_spi_config_t *cfg, void **out)
{
    assert(bus == expected_bus && out == &output);
    ++calls;
    if (!adjust) {
        assert(cfg == original);
    } else {
        assert(cfg && cfg != original);
        esp_lcd_panel_io_spi_config_t expected = *original;
#if APP_DISPLAY_PSRAM_DMA_DIRECT && CONFIG_SPIRAM
        expected.flags.psram_dma_direct = true;
#else
        if (expected.trans_queue_depth > 2) expected.trans_queue_depth = 2;
#endif
        assert(!memcmp(&expected, cfg, sizeof expected));
    }
    *out = &output;
    return 103; // original driver's result must propagate
}

static void check(int bus, const esp_lcd_panel_io_spi_config_t *cfg, bool panel)
{
    esp_lcd_panel_io_spi_config_t before;
    if (cfg) memcpy(&before, cfg, sizeof before);
    expected_bus = bus;
    original = cfg;
    adjust = panel;
    calls = 0;
    output = NULL;
    assert(__wrap_esp_lcd_new_panel_io_spi(bus, cfg, &output) == 103);
    assert(calls == 1 && output == &output);
    if (cfg) assert(!memcmp(&before, cfg, sizeof before));
}

static bool callback(void *ctx) { return ctx == &output; }

int main(void)
{
    esp_lcd_panel_io_spi_config_t panel = {
        .cs_gpio_num = BSP_LCD_CS, .dc_gpio_num = -1, .pclk_hz = 40000000,
        .lcd_cmd_bits = 32, .lcd_param_bits = 8, .trans_queue_depth = 10,
        .flags = {.quad_mode = true, .lsb_first = true},
        .user_ctx = &output, .on_color_trans_done = callback,
        .cs_ena_pretrans = 2, .cs_ena_posttrans = 1,
    };
    check(BSP_LCD_SPI_HOST, &panel, true);
    check(BSP_LCD_SPI_HOST, NULL, false);
    check(BSP_LCD_SPI_HOST + 1, &panel, false);
    esp_lcd_panel_io_spi_config_t other = panel;
    other.cs_gpio_num--;
    check(BSP_LCD_SPI_HOST, &other, false);
    other = panel;
    other.flags.quad_mode = false;
    check(BSP_LCD_SPI_HOST, &other, false);
    other = panel;
    other.lcd_cmd_bits = 8;
    check(BSP_LCD_SPI_HOST, &other, false);
    other = panel;
    other.lcd_param_bits = 16;
    check(BSP_LCD_SPI_HOST, &other, false);
    panel.trans_queue_depth = 1;
    check(BSP_LCD_SPI_HOST, &panel, true);
    puts("CO5300 DMA queue limit, configuration and unrelated IO PASS");
}
