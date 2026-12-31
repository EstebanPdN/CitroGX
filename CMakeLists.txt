cmake_minimum_required(VERSION 3.21)
project(CitroGX VERSION 1.0.0 LANGUAGES C CXX)

# Only the tests and the standalone GBA example need a generated fixture.
function(citrogx_gba_checks target)
    set(fixture "${CMAKE_CURRENT_BINARY_DIR}/gba_flow_fixture.h")
    add_custom_command(
        OUTPUT "${fixture}"
        COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tests/generate_gba_flow.py"
                --output "${fixture}"
        DEPENDS tests/generate_gba_flow.py tools/gba_aot.py
        VERBATIM)
    target_sources(${target} PRIVATE "${fixture}")
    target_include_directories(${target} PRIVATE include tests "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
endfunction()

option(CITROGX_HOST_TESTS "Build the host tests only" OFF)
if(CITROGX_HOST_TESTS)
    enable_testing()
    add_executable(contracts tests/contracts.cpp)
    target_compile_features(contracts PRIVATE cxx_std_20)
    target_include_directories(contracts PRIVATE include src)
    add_test(NAME contracts COMMAND contracts)
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    add_executable(gba_contracts tests/gba.c)
    target_compile_features(gba_contracts PRIVATE c_std_11)
    citrogx_gba_checks(gba_contracts)
    add_test(NAME gba_contracts COMMAND gba_contracts)
    add_test(NAME shaders COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders.py")

    # The picture tests need picasso from devkitPro to assemble the vertex programs.
    find_program(CITROGX_PICASSO picasso
        HINTS "$ENV{DEVKITPRO}/tools/bin" "$ENV{HOME}/devkitpro/tools/bin" /opt/devkitpro/tools/bin)
    if(CITROGX_PICASSO)
        add_subdirectory(host)
        add_executable(pictures tests/pictures.cpp)
        target_include_directories(pictures PRIVATE src)
        target_link_libraries(pictures PRIVATE citrogx_host)
        add_test(NAME pictures COMMAND pictures)
    else()
        message(STATUS "picasso was not found. This build has no picture tests.")
    endif()
    return()
endif()

if(NOT NINTENDO_3DS OR NOT CTR_PICASSO_EXE)
    message(FATAL_ERROR "Use the devkitPro 3DS toolchain with picasso. See README.md.")
endif()
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/shaders")
add_custom_command(
    OUTPUT "${shader_dir}/programs.cpp" "${shader_dir}/scene_paths.inc"
    BYPRODUCTS "${shader_dir}/programs.shbin"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_dir}"
    COMMAND "${CTR_PICASSO_EXE}" -o "${shader_dir}/programs.shbin"
            src/shaders/scene.v.pica src/shaders/hand.v.pica
    COMMAND "${Python3_EXECUTABLE}" -IB tools/scene_paths.py "${shader_dir}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS src/shaders/scene.v.pica src/shaders/hand.v.pica
            tools/scene_paths.py tools/pica_shader_paths.py
    COMMENT "Check and pack the PICA200 vertex programs"
    VERBATIM
)

ctr_add_shader_library(citrogx_canvas src/shaders/canvas.v.pica)
dkp_add_embedded_binary_library(citrogx_canvas_bin citrogx_canvas)

add_library(citrogx STATIC
    src/canvas.cpp
    src/bounds.cpp
    src/device.cpp
    src/geometry.cpp
    src/material.cpp
    src/painter.cpp
    src/post.cpp
    src/program_words.c
    src/render.cpp
    src/video.cpp
    "${shader_dir}/programs.cpp"
    "${shader_dir}/scene_paths.inc"
)
add_library(CitroGX::CitroGX ALIAS citrogx)
target_compile_features(citrogx PUBLIC cxx_std_20)
target_include_directories(citrogx PUBLIC include PRIVATE "${shader_dir}")
target_compile_options(citrogx PRIVATE -Wall -Wextra
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-rtti;-fno-strict-aliasing>")
target_link_libraries(citrogx PUBLIC ctru m PRIVATE citrogx_canvas_bin)

option(CITROGX_EXAMPLE "Build the examples" ${PROJECT_IS_TOP_LEVEL})
if(CITROGX_EXAMPLE)
    add_executable(canvas examples/canvas/main.cpp)
    target_link_libraries(canvas PRIVATE CitroGX::CitroGX)
    target_compile_options(canvas PRIVATE -Wall -Wextra)
    ctr_create_3dsx(canvas NOSMDH)

    add_executable(gba_native examples/gba/main.cpp)
    target_link_libraries(gba_native PRIVATE CitroGX::CitroGX)
    citrogx_gba_checks(gba_native)
    ctr_create_3dsx(gba_native NOSMDH)

    # The larger examples share shapes, textures and scenes.
    add_library(scenes STATIC
        examples/scenes/cave.cpp
        examples/scenes/figures.cpp
        examples/scenes/island.cpp
        examples/scenes/room.cpp
    )
    target_link_libraries(scenes PUBLIC CitroGX::CitroGX)
    target_compile_options(scenes PRIVATE -Wall -Wextra)
    foreach(example IN ITEMS triangle cube materials effects)
        add_executable(${example} examples/${example}/main.cpp)
        target_link_libraries(${example} PRIVATE scenes)
        ctr_create_3dsx(${example} NOSMDH)
    endforeach()
endif()
