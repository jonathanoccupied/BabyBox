set(local_dir "${CMAKE_CURRENT_LIST_DIR}/../../build-local")
set(private_includes "")
if(IS_DIRECTORY "${local_dir}")
    list(APPEND private_includes "${local_dir}")
endif()
idf_component_register(
    SRCS "audio_cards.c" "voice_cache.c" "agent_client.c" "captions.c" "recording_sync.c" "thumbnails.c" "link_http.c" "link_key.c" "link_wifi.c" "assistant.c" "talk.c"
         "toy_memory.c" "media_sync.c" "sync_guard.c" "media_catalog.c" "volc_voice.c" "stream_buffer.c"
         "nand_mount.c" "learning_link.c" "media_store.c" "media_persist.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS ${private_includes}
    PRIV_REQUIRES app_media app_config esp_wifi esp_netif esp_event esp_hw_support esp_timer
        esp_http_client nvs_flash mbedtls freertos heap log espressif__cjson
        esp_blockdev esp-mosaico-bsp espressif__spi_nand_flash joltwallet__littlefs)
# Size-optimize control paths to leave room for the power driver in the
# existing OTA slot. Keep stream buffers and media decoding at full speed.
set_source_files_properties(agent_client.c link_key.c link_wifi.c recording_sync.c
    toy_memory.c media_sync.c sync_guard.c media_catalog.c audio_cards.c
    nand_mount.c learning_link.c media_store.c media_persist.c thumbnails.c
    PROPERTIES COMPILE_OPTIONS "-Os")
if(EXISTS "${local_dir}/studio.h" AND EXISTS "${local_dir}/setup.h")
    message(FATAL_ERROR "BabyBox Studio and legacy direct setup cannot share a firmware build")
endif()
if(EXISTS "${local_dir}/studio.h")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE XT_STUDIO=1)
endif()
if(EXISTS "${local_dir}/setup.h")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE XT_SETUP=1)
endif()
file(GLOB optional_headers CONFIGURE_DEPENDS "${local_dir}/studio.h" "${local_dir}/setup.h")
