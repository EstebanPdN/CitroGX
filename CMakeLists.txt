cmake_minimum_required(VERSION 3.21)
project(CitroGX VERSION 1.0.0 LANGUAGES C CXX)

include(cmake/CitroGXLua50.cmake)

option(CITROGX_HOST_TESTS "Build the host tests only" OFF)
if(CITROGX_HOST_TESTS)
    enable_testing()
    add_executable(contracts tests/contracts.cpp src/ds/uniforms.cpp)
    citrogx_lua50(contracts examples/lua50/demo.json)
    citrogx_lua50(contracts tests/lua50_flow.json lua50_flow.inc)
    target_compile_features(contracts PRIVATE cxx_std_20)
    target_include_directories(contracts PRIVATE include src)
    add_test(NAME contracts COMMAND contracts)
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    foreach(module IN ITEMS controls geometry program sequence textures)
        add_test(NAME ds_${module} COMMAND "${Python3_EXECUTABLE}" -IB
                 "${CMAKE_CURRENT_SOURCE_DIR}/tests/ds_${module}.py")
    endforeach()
    add_test(NAME lua50_aot COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tests/lua50_aot.py")
    add_test(NAME port_inventory COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tests/port_inventory.py")
    add_executable(lua50_demo examples/lua50/main.cpp)
    target_compile_features(lua50_demo PRIVATE cxx_std_20)
    citrogx_lua50(lua50_demo examples/lua50/demo.json)
    add_test(NAME lua50_demo COMMAND lua50_demo)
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

add_subdirectory(src/ds)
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
target_compile_features(citrogx PUBLIC cxx_std_20)
target_include_directories(citrogx PUBLIC include PRIVATE "${shader_dir}")
target_compile_options(citrogx PRIVATE -Wall -Wextra
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-rtti;-fno-strict-aliasing>")
target_link_libraries(citrogx PUBLIC CitroGX::DS ctru m)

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

option(CITROGX_3DS_CONTRACTS "Build the contract checks as a standalone 3DSX" OFF)
if(CITROGX_3DS_CONTRACTS)
    add_executable(contracts tests/contracts.cpp)
    citrogx_lua50(contracts examples/lua50/demo.json)
    citrogx_lua50(contracts tests/lua50_flow.json lua50_flow.inc)
    target_include_directories(contracts PRIVATE src)
    target_link_libraries(contracts PRIVATE CitroGX::CitroGX)
    ctr_create_3dsx(contracts NOSMDH)
    add_executable(lua50_benchmark examples/lua50/benchmark.cpp)
    target_link_libraries(lua50_benchmark PRIVATE CitroGX::CitroGX)
    citrogx_lua50(lua50_benchmark examples/lua50/demo.json)
    ctr_create_3dsx(lua50_benchmark NOSMDH)
endif()
