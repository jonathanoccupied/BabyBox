// SPDX-License-Identifier: Apache-2.0
#include "app_display.h"
#include <assert.h>

int main(void)
{
    esp_gsp_esp_lcd_config_t config = {0};
    assert(app_display_init(NULL) == ESP_ERR_INVALID_ARG);
    assert(app_display_init(&config) == ESP_OK);
    assert(config.perf_log && config.task_priority == 5);
    assert(config.display.hw.te_enabled && config.display.hw.swap_bytes);
    assert(config.render_alignment.x_pixels == 4 && config.render_alignment.width_pixels == 4);
    assert(config.display.drawbuf.buffers == 2 && config.display.drawbuf.lines > 0);
    assert(config.display.drawbuf.lines * 480 * 2 * 2 + 4096 <= 33 * 1024);
    assert(480 % config.display.drawbuf.lines == 0);
    assert(config.display.drawbuf.te_compose_buffers <= 1);
    return 0;
}
