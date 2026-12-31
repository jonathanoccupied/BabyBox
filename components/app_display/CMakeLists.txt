idf_component_register(SRCS "app_display.c"
    INCLUDE_DIRS "include"
    REQUIRES esp-gsp
    PRIV_REQUIRES esp-mosaico-bsp esp_lcd esp_display_present log)

if(CONFIG_IDF_TARGET_ESP32S31)
    # BSP supplies a private SPI IO config. Change only the onboard panel.
    target_sources(${COMPONENT_LIB} PRIVATE "panel_spi.c")
    # Pull the wrapper from this static archive even if its BSP caller appears later.
    target_link_options(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=esp_lcd_new_panel_io_spi"
        "-Wl,-u,__wrap_esp_lcd_new_panel_io_spi")
    option(APP_DISPLAY_PSRAM_DMA_DIRECT "Use direct PSRAM DMA on the S31 CO5300" ON)
    if(APP_DISPLAY_PSRAM_DMA_DIRECT)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_DISPLAY_PSRAM_DMA_DIRECT=1)
    endif()
endif()
