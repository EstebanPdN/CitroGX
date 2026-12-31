# Separate command queue and asset layout. Only consumers of this target see <render/...>.
set(hd_tools "${CMAKE_CURRENT_SOURCE_DIR}/../tools/hd")
set(hd_shaders "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(hd_vertex src/shaders/scene.v.pica src/shaders/hand.v.pica)
add_custom_command(
    OUTPUT "${hd_shaders}/programs.cpp" "${hd_shaders}/scene_paths.inc"
    BYPRODUCTS "${hd_shaders}/programs.shbin"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${hd_shaders}"
    COMMAND "${CTR_PICASSO_EXE}" -o "${hd_shaders}/programs.shbin" ${hd_vertex}
    COMMAND "${Python3_EXECUTABLE}" -IB "${hd_tools}/check_pica_shader.py" "${hd_shaders}/programs.shbin"
    COMMAND "${Python3_EXECUTABLE}" -IB "${hd_tools}/scene_paths.py" "${hd_shaders}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS ${hd_vertex} "${hd_tools}/check_pica_shader.py" "${hd_tools}/scene_paths.py"
            "${hd_tools}/../pica_shader_paths.py"
    VERBATIM)
add_library(citrogx_hd STATIC
    src/check_lists.cpp src/decal.cpp src/device.cpp src/painter.cpp src/painter_old.cpp
    src/program_words.c src/render.cpp src/sunlight.cpp src/veil.cpp src/video.cpp
    "${hd_shaders}/programs.cpp" "${hd_shaders}/scene_paths.inc")
add_library(CitroGX::HD ALIAS citrogx_hd)
target_compile_features(citrogx_hd PUBLIC cxx_std_20)
target_include_directories(citrogx_hd PUBLIC include "${CMAKE_CURRENT_SOURCE_DIR}/../include" PRIVATE "${hd_shaders}")
target_link_libraries(citrogx_hd PUBLIC ctru m)
target_compile_options(citrogx_hd PRIVATE -Wall -Wextra -fno-strict-aliasing -fdata-sections
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-Wno-missing-field-initializers>")
set_source_files_properties(src/program_words.c PROPERTIES COMPILE_OPTIONS -fshort-enums)
