cmake_minimum_required(VERSION 3.21)
project(CitroGX VERSION 1.0.0 LANGUAGES C CXX)

option(CITROGX_HOST_TESTS "Build the host tests only" OFF)
if(CITROGX_HOST_TESTS)
    enable_testing()
    add_executable(contracts tests/contracts.cpp)
    target_compile_features(contracts PRIVATE cxx_std_20)
    target_include_directories(contracts PRIVATE include src)
    add_test(NAME contracts COMMAND contracts)
    add_subdirectory(tools/n64)
    foreach(name IN ITEMS fast3d n64_geometry n64_rect n64_surface n64_commands)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE CitroGX::Fast3D)
        add_test(NAME ${name} COMMAND ${name})
    endforeach()
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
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
    BYPRODUCTS "${shader_dir}/programs.shbin" "${shader_dir}/n64.shbin"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_dir}"
    COMMAND "${CTR_PICASSO_EXE}" -o "${shader_dir}/programs.shbin"
            src/shaders/scene.v.pica src/shaders/hand.v.pica
    COMMAND "${CTR_PICASSO_EXE}" -o "${shader_dir}/n64.shbin"
            src/shaders/n64.v.pica src/shaders/hand.v.pica
    COMMAND "${Python3_EXECUTABLE}" -IB tools/scene_paths.py "${shader_dir}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS src/shaders/scene.v.pica src/shaders/hand.v.pica src/shaders/n64.v.pica
            tools/scene_paths.py tools/pica_shader_paths.py
    COMMENT "Check and pack the PICA200 vertex programs"
    VERBATIM
)

add_library(citrogx STATIC
    src/bounds.cpp
    src/device.cpp
    src/geometry.cpp
    src/material.cpp
    src/n64.cpp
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

# Optional generated fixture. Never build the converter with the console toolchain.
set(CITROGX_N64_FIXTURE "" CACHE PATH "Directory containing shapes.bin and shapes.inc from fast3d")
if(CITROGX_EXAMPLE AND CITROGX_N64_FIXTURE)
    set(pack "${CITROGX_N64_FIXTURE}/shapes.bin")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${pack}")
    file(READ "${pack}" data HEX)
    string(REGEX REPLACE "([0-9A-Fa-f][0-9A-Fa-f])" "0x\\1," data "${data}")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/pack.inc" "${data}\n")
    add_executable(n64 examples/n64/main.cpp)
    target_include_directories(n64 PRIVATE "${CITROGX_N64_FIXTURE}" "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(n64 PRIVATE CitroGX::CitroGX)
    ctr_create_3dsx(n64 NOSMDH)
endif()
