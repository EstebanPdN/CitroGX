cmake_minimum_required(VERSION 3.21)
project(CitroGX VERSION 1.0.0 LANGUAGES C CXX)

option(CITROGX_HOST_TESTS "Build the host tests only" OFF)
option(CITROGX_DEVICE_TESTS "Build the on-device regression checks" OFF)
if(CITROGX_HOST_TESTS OR CITROGX_DEVICE_TESTS)
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    set(fixture "${CMAKE_CURRENT_BINARY_DIR}/doom-fixture")
    add_custom_command(
        OUTPUT "${fixture}/fixture.inc" "${fixture}/lod_zs_native.inc" "${fixture}/lod_acs_native.inc"
        BYPRODUCTS "${fixture}/doom-coverage.json"
        COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tests/doom_fixture.py" "${fixture}"
        DEPENDS tests/doom_fixture.py tools/doom/compile.py tools/doom/zscript.py tools/doom/acs.py
        VERBATIM)
    add_executable(doom_native tests/doom_native.cpp "${fixture}/fixture.inc")
    target_compile_features(doom_native PRIVATE cxx_std_17)
    target_include_directories(doom_native PRIVATE include "${fixture}")
endif()

if(CITROGX_HOST_TESTS)
    enable_testing()
    add_test(NAME doom_native COMMAND doom_native)
    add_test(NAME doom_converters COMMAND "${Python3_EXECUTABLE}" -IB
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/doom_converters.py")
    add_executable(contracts tests/contracts.cpp)
    target_compile_features(contracts PRIVATE cxx_std_20)
    target_include_directories(contracts PRIVATE include src)
    add_test(NAME contracts COMMAND contracts)
    add_executable(doom_materials tests/doom_materials.cpp)
    target_compile_features(doom_materials PRIVATE cxx_std_20)
    target_include_directories(doom_materials PRIVATE include)
    add_test(NAME doom_materials COMMAND doom_materials)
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

add_library(citrogx STATIC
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
option(CITROGX_SHORT_QUEUE "Reserve two command lists instead of four" OFF)
if(CITROGX_SHORT_QUEUE)
    target_compile_definitions(citrogx PRIVATE CITROGX_SHORT_QUEUE=1)
endif()
target_compile_features(citrogx PUBLIC cxx_std_20)
target_include_directories(citrogx PUBLIC include PRIVATE "${shader_dir}")
target_compile_options(citrogx PRIVATE -Wall -Wextra
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-rtti;-fno-strict-aliasing>")
target_link_libraries(citrogx PUBLIC ctru m)

option(CITROGX_EXAMPLE "Build the examples" ${PROJECT_IS_TOP_LEVEL})
if(CITROGX_EXAMPLE)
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

if(CITROGX_DEVICE_TESTS)
    target_link_libraries(doom_native PRIVATE ctru m)
    ctr_create_3dsx(doom_native NOSMDH)
    add_executable(offscreen tests/offscreen.cpp)
    target_link_libraries(offscreen PRIVATE CitroGX::CitroGX)
    ctr_create_3dsx(offscreen NOSMDH)
endif()
