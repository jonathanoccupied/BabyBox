# BabyBox · Display and touch

[Application guide](../../README.md) · [Interface](../app_hello/README.md) · [Playback](../app_media/README.md)

`app_display`

The display adapter configures GSP for the BSP panel and optional touch input.
It owns RGB565 output, byte order, rotation, TE synchronization and render alignment.
The interface controller owns navigation and gestures.
The public dependency is ESP-GSP. BSP, display-present, LCD and logging are private
implementation dependencies. There is no dependency on `app_hello` or `main`.

```c
esp_gsp_esp_lcd_config_t display;
esp_err_t err = app_display_init(&display);
/* On ESP_OK, pass &display to esp_gsp_esp_lcd_start with the bundle config. */
```

The CO5300 QSPI panel requires both the refresh window's X origin and width to
be multiples of 4 pixels. `app_display_init()` explicitly sets GSP's
`render_alignment.x_pixels = 4` and `render_alignment.width_pixels = 4` on the
device. Keep both values. GSP defaults to no expansion, and the BSP's area rounder
only handles LVGL. Existing generated applications must apply the same change
to their device display configuration. Updating the template does not patch them.

After changing display initialization, verify partial refresh on the physical
panel. Repeat a lab task, watch the reading reward animation and swipe
through several media pages. Check for shifted pixels, corruption and stale
regions. Host simulation and Iris screenshots cannot establish panel alignment.
Iris captures the pixel buffer before the panel transfer.

Call once from boot, before GSP starts. Do not call from ISR or concurrently.
Configuration is copied to caller storage only on success. Hardware handles are
borrowed from the singleton BSP and remain alive until reboot. Optional touch
failure yields `ESP_OK` with `display.touch == NULL`. Display failure propagates.
The caller owns configuration storage. Do not free those
handles or reinitialize the BSP while GSP uses them. Resolution, pixel clock (Hz),
rotation and TE wiring come from BSP settings. NULL output returns
`ESP_ERR_INVALID_ARG`. Missing panel/io returns `ESP_ERR_INVALID_STATE`. Other
display initialization errors propagate from the BSP.
Hardware initialization may block using driver timeouts. There is no additional
application deadline. Partial hardware initialization is not rolled back. Keep
Vibe Mode available if UI startup cannot proceed.

## CO5300 SPI queue on ESP32-S31

The BSP constructs its own panel IO configuration inside `bsp_display_new()`.
Its public display settings do not expose SPI queue depth. The application
therefore uses the linker's `--wrap=esp_lcd_new_panel_io_spi` on this target.
The matching `-u` option makes the linker extract the wrapper from the static
application archive even when it encounters the BSP's reference later.
The wrapper checks the onboard bus, CS pin, quad mode and 32-bit command /
8-bit parameter format. It leaves unrelated SPI clients, the panel clock
and TE synchronization unchanged.

On the S31, `APP_DISPLAY_PSRAM_DMA_DIRECT=ON` enables direct transfer of
aligned PSRAM color data and preserves the BSP queue depth. This keeps
the SPI bus fed while the CPU is busy with JPEG frames or Wi-Fi. For an
existing CMake cache that still selects OFF, set the option explicitly
during reconfiguration. The OFF profile and chips without PSRAM DMA use
internal staging with a two-transfer limit. Each in-flight staged chunk
can otherwise retain roughly 8 KiB of internal memory.

The renderer uses two 15-line RGB565 tiles. The copy worker can convert
one tile to panel byte order while GSP draws the next. Both tiles together
occupy 28,800 bytes, plus a 4 KiB worker stack. A single full-screen
composition buffer stays in PSRAM. Priority 5 matches the media worker.
Verify the boot log reports `drawbuf=15x2` and `async_copy=1`. During
playback, compare GSP cadence and overwritten frames, and check for SPI
underflow, display corruption and transfer failures.

Run `sh tests/run_panel.sh` on macOS to check configuration forwarding and
both DMA modes. The tests use a stand-in for the original constructor.
Verify the actual wrapper symbol in the firmware link map after SDK upgrades.
If the BSP exposes queue depth directly, use that setting and remove the wrap.
