idf_component_register(SRCS "app_hello.c" "settings.c" "settings_draw.c" "board_settings.c" "activities.c" "lab/levels.c" "reading/deck.c" "reading/game.c" "reading/ink.c" "reading/layout.c"
    lab/ball_world.c lab/water_world.c lab/force_world.c lab/light_world.c lab/engineer_world.c
    "reading_audio.c" "lab/game.c" "lab/physics.c" "lab/paint.c" "lab/art.c" "lab/audio.c"
    "gallery.c" "audio_rows.c" "music_resume.c" "captions/caption.c" "scene.c" "library.c" "board.c" "bear_image.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES esp-gsp
    PRIV_REQUIRES espressif__zlib esp-mosaico-bsp esp_mosaico_app_recovery nvs_flash esp_hw_support app_link app_media app_speech esp_partition esp_timer freertos heap log
                  espressif__esp_new_jpeg esp_iris)
# Keep the image inside the fixed application slot. Preserve the existing
# optimization level for frame copies, speech, media, and the JPEG pipeline.
set_source_files_properties(settings.c settings_draw.c activities.c board_settings.c
    reading/game.c reading/layout.c scene.c gallery.c audio_rows.c music_resume.c
    lab/ball_world.c lab/water_world.c lab/force_world.c lab/light_world.c lab/engineer_world.c
    lab/levels.c lab/art.c lab/paint.c lab/physics.c lab/game.c lab/audio.c
    PROPERTIES COMPILE_OPTIONS "-Os")
# Keep the original RGB565 atlas byte-for-byte after one lazy inflation.
set(atlas "${CMAKE_CURRENT_SOURCE_DIR}/reading/pictures.bin")
set(packed "${CMAKE_CURRENT_BINARY_DIR}/pictures.z")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${atlas}")
file(SIZE "${atlas}" atlas_bytes)
execute_process(COMMAND "${PYTHON}" -c
    "import pathlib,sys,zlib; p,q=map(pathlib.Path,sys.argv[1:]); q.write_bytes(zlib.compress(p.read_bytes(),9))"
    "${atlas}" "${packed}" COMMAND_ERROR_IS_FATAL ANY)
target_compile_definitions(${COMPONENT_LIB} PRIVATE LESSON_ATLAS_BYTES=${atlas_bytes})
target_add_binary_data(${COMPONENT_LIB} "${packed}" BINARY RENAME_TO lesson_pictures ALIGN 4)
# Keep the JPEGs in application rodata, independent of the GSP and media partitions.
foreach(number RANGE 0 47)
    set(stem "${number}")
    if(number LESS 10)
        set(stem "0${number}")
    endif()
    target_add_binary_data(${COMPONENT_LIB} "bear/${stem}.jpg" BINARY
                           RENAME_TO "bear_${number}" ALIGN 16)
endforeach()
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/gsp_bundle.cmake")
mosaico_gsp_add_ui_bundle(${COMPONENT_LIB} "ui/main.json")
