cmake_minimum_required(VERSION 3.20)
project(babybox_backend LANGUAGES C)

if(NOT ESP_GSP_COMPONENT_DIR AND DEFINED ENV{ESP_GSP_COMPONENT_DIR})
    set(ESP_GSP_COMPONENT_DIR "$ENV{ESP_GSP_COMPONENT_DIR}")
endif()
if(NOT ESP_GSP_COMPONENT_DIR)
    foreach(candidate IN ITEMS
            "${CMAKE_CURRENT_LIST_DIR}/../../../managed_components/espressif__esp-gsp")
        get_filename_component(candidate "${candidate}" ABSOLUTE)
        if(EXISTS "${candidate}/tools/sim_bridge/CMakeLists.txt")
            set(ESP_GSP_COMPONENT_DIR "${candidate}")
            break()
        endif()
    endforeach()
endif()
if(NOT EXISTS "${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge/CMakeLists.txt")
    message(FATAL_ERROR
        "Install espressif/esp-gsp first, or set ESP_GSP_COMPONENT_DIR")
endif()

add_subdirectory("${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge" sim_bridge)
gsp_add_backend(babybox_backend
    SOURCES ../lab/ball_world.c ../lab/water_world.c ../lab/force_world.c ../lab/light_world.c ../lab/engineer_world.c
        settings_pc.c ../settings.c ../settings_draw.c ../activities.c ../lab/levels.c ../lab/game.c ../lab/family.c ../lab/family_art.c ../lab/story.c ../lab/story_art.c ../lab/story_view.c ../lab/physics.c ../lab/paint.c ../lab/art.c ../lab/audio.c
        ../reading/deck.c ../reading/game.c ../reading/ink.c ../reading/layout.c reading_pc.c
        ../app_hello.c ../gallery.c ../audio_rows.c ../music_resume.c ../captions/caption.c ../scene.c platform_pc.c bear_image.c
    INCLUDE_DIRECTORIES ../include ..
    SCENES ../ui/main.json)
target_compile_definitions(babybox_backend PRIVATE
    STORY_PATH="${CMAKE_CURRENT_LIST_DIR}/../../../media/story.bin"
    LAB_HINT_PATH="${CMAKE_CURRENT_LIST_DIR}/../../../media/hints.bin"
    LAB_AUDIO_PATH="${CMAKE_CURRENT_LIST_DIR}/../../../media/lab.bin"
    EXPLORE_PATH="${CMAKE_CURRENT_LIST_DIR}/../../../media/explore.bin"
    READING_PATH="${CMAKE_CURRENT_LIST_DIR}/../../../media/reading.bin"
    PICTURES_PATH="${CMAKE_CURRENT_LIST_DIR}/../reading/pictures.bin"
    CAPTION_FONT_PATH="${CMAKE_CURRENT_LIST_DIR}/../captions/zh24.bin"
    BEAR_FRAME_DIR="${CMAKE_CURRENT_LIST_DIR}/../bear")
target_link_libraries(babybox_backend PRIVATE z
    "-framework AudioToolbox" "-framework CoreGraphics" "-framework ImageIO" "-framework CoreFoundation")
