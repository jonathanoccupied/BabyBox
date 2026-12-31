idf_component_register(
    SRCS "app_media.c" "media_core.c" "message_store.c" "message_archive.c" "message_cards.c" "media_video.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp-mosaico-bsp esp_codec_dev esp_driver_jpeg esp_partition esp_timer freertos heap log pthread)
