idf_component_register(
    INCLUDE_DIRS "include"
    SRCS app_config.c
    PRIV_REQUIRES mbedtls esp_mosaico_app_recovery
    REQUIRES esp_common
)
