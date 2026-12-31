idf_component_register(SRCS "app_speech.c" "speech_models.c" "speech_cloud.c" "speech_echo.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp-sr esp-mosaico-bsp esp_partition log freertos heap)
