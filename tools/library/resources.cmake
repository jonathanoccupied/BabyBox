# The read-only content pack and SR model travel with the app. Never stage messages.
file(GLOB_RECURSE library_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/media/*")
# Keep all household speech outside the tracked public media directory.
file(GLOB lab_extra CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/build-local/lab-extra.bin")
if(lab_extra)
    list(APPEND library_files "${lab_extra}")
    set(extra_args --lab-extra "${lab_extra}")
endif()
set(library_image "${CMAKE_BINARY_DIR}/library.bin")
set(caption_font "${PROJECT_SOURCE_DIR}/components/app_hello/captions/zh24.bin")
set(picture_atlas "${PROJECT_SOURCE_DIR}/components/app_hello/reading/pictures.bin")
set(packer "${PROJECT_SOURCE_DIR}/tools/library/pack.py")
# Changing the set of inputs (including a deletion) must invalidate the image.
set(library_inputs "${CMAKE_BINARY_DIR}/library-inputs.txt")
file(GENERATE OUTPUT "${library_inputs}" CONTENT "${library_files}\n")
add_custom_command(OUTPUT "${library_image}"
    COMMAND "${PYTHON}" "${packer}" --font "${caption_font}" --atlas "${picture_atlas}" ${extra_args} --output "${library_image}"
    DEPENDS "${picture_atlas}" "${caption_font}" "${packer}" "${library_inputs}" ${library_files}
    COMMENT "Packing offline media" VERBATIM)
add_custom_target(babybox-library ALL DEPENDS "${library_image}")
set_property(GLOBAL APPEND PROPERTY MOSAICO_SYSTEM_UPDATE_DATA_LABELS model library)
set_property(GLOBAL PROPERTY MOSAICO_SYSTEM_UPDATE_DATA_model_IMAGE "${CMAKE_BINARY_DIR}/srmodels/srmodels.bin")
set_property(GLOBAL PROPERTY MOSAICO_SYSTEM_UPDATE_DATA_model_TARGET srmodels_bin)
set_property(GLOBAL PROPERTY MOSAICO_SYSTEM_UPDATE_DATA_library_IMAGE "${library_image}")
set_property(GLOBAL PROPERTY MOSAICO_SYSTEM_UPDATE_DATA_library_TARGET babybox-library)
