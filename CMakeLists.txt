cmake_minimum_required(VERSION 3.16)
set(MOSAICO_UTILS_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-mosaico-utils")
set(MOSAICO_BSP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-mosaico-bsp")
if(NOT SDKCONFIG)
    set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
endif()
if(NOT SDKCONFIG_DEFAULTS)
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.application.defaults")
endif()
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/gsp_compiler.cmake")
list(APPEND EXTRA_COMPONENT_DIRS
    "${MOSAICO_UTILS_ROOT}/mosaico-tools/components/esp_mosaico_app_recovery"
    "${MOSAICO_UTILS_ROOT}/mosaico-tools/components/esp_mosaico_gsp_bundle"
    "${MOSAICO_UTILS_ROOT}/mosaico-tools/components/esp_mosaico_gsp_iris")
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/mosaico_idf_project.cmake")
list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.boot.defaults")
project(babybox VERSION 2.1.0)
include("${CMAKE_CURRENT_LIST_DIR}/tools/library/resources.cmake")
# Keep local development bundles distinct from a published release.
set(PROJECT_VERSION "${CONFIG_APP_PROJECT_VER}")
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/system_update.cmake")

# The SDK maps app/IDF paths. Recovery is compiled from a sibling workspace.
idf_component_get_property(recovery_target esp_mosaico_app_recovery COMPONENT_LIB)
get_filename_component(utilities "${MOSAICO_UTILS_ROOT}" ABSOLUTE)
target_compile_options(${recovery_target} PRIVATE "-fmacro-prefix-map=${utilities}=/mosaico")
