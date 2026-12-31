cmake_minimum_required(VERSION 3.21)
project(CitroGX VERSION 1.1.0 LANGUAGES C CXX)

include(cmake/CitroGXLua50.cmake)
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

# Plain C preparation code. Each object is pulled in only when referenced.
# The console build folds both objects into libcitrogx.a.
add_library(citrogx_snes OBJECT src/snes/scanline.c src/snes/audio.c)
target_include_directories(citrogx_snes PUBLIC include)
target_compile_features(citrogx_snes PUBLIC c_std_11)
target_compile_options(citrogx_snes PRIVATE -Wall -Wextra)

function(citrogx_snes_checks)
    set(overlays "${CMAKE_CURRENT_BINARY_DIR}/snes_overlays.c")
    add_custom_command(
        OUTPUT "${overlays}"
        COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tests/snes_overlays.py" "${overlays}"
        DEPENDS tests/snes_overlays.py tools/snes/overlays.py
        COMMENT "Fold the synthetic tile overlays into native data"
        VERBATIM)
    add_executable(snes tests/snes.c tests/snes_cases.c tests/snes_tiles.c
                   tests/snes_scanline.c tests/snes_audio.c "${overlays}")
    target_compile_options(snes PRIVATE -Wall -Wextra)
    if(CITROGX_HOST_TESTS)
        target_link_libraries(snes PRIVATE citrogx_snes)
        add_test(NAME snes COMMAND snes)
    else()
        target_sources(snes PRIVATE tests/snes_planes.c tests/rgb5.c)
        target_link_libraries(snes PRIVATE CitroGX::CitroGX)
        ctr_create_3dsx(snes NOSMDH)
    endif()
endfunction()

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
    add_executable(snes_contracts tests/snes.cpp)
    target_compile_features(snes_contracts PRIVATE cxx_std_20)
    target_include_directories(snes_contracts PRIVATE include)
    target_compile_options(snes_contracts PRIVATE -Wall -Wextra)
    add_test(NAME snes_contracts COMMAND snes_contracts)
    add_executable(contracts tests/contracts.cpp src/ds/uniforms.cpp)
    citrogx_lua50(contracts examples/lua50/demo.json)
    citrogx_lua50(contracts tests/lua50_flow.json lua50_flow.inc)
    target_compile_features(contracts PRIVATE cxx_std_20)
    target_include_directories(contracts PRIVATE include src)
    add_test(NAME contracts COMMAND contracts)
    foreach(sample IN ITEMS normals seams shadows thin_band)
        add_executable(${sample} tests/${sample}.cpp)
        target_compile_features(${sample} PRIVATE cxx_std_20)
        target_include_directories(${sample} PRIVATE include)
        target_compile_options(${sample} PRIVATE -UNDEBUG)
        add_test(NAME ${sample} COMMAND ${sample})
    endforeach()
    # The picture tests need picasso from devkitPro to assemble the vertex programs.
    find_program(CITROGX_PICASSO picasso
        HINTS "$ENV{DEVKITPRO}/tools/bin" "$ENV{HOME}/devkitpro/tools/bin" /opt/devkitpro/tools/bin)
    find_package(Threads REQUIRED)
    add_subdirectory(tests/hd)
    add_subdirectory(tools/n64)
    foreach(name IN ITEMS fast3d n64_geometry n64_rect n64_surface n64_commands)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE CitroGX::Fast3D)
        add_test(NAME ${name} COMMAND ${name})
    endforeach()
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
    add_executable(gba_contracts tests/gba.c)
    target_compile_features(gba_contracts PRIVATE c_std_11)
    citrogx_gba_checks(gba_contracts)
    add_test(NAME gba_contracts COMMAND gba_contracts)
    citrogx_snes_checks()
    add_test(NAME doom_native COMMAND doom_native)
    add_test(NAME doom_converters COMMAND "${Python3_EXECUTABLE}" -IB
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/doom_converters.py")
    add_executable(doom_materials tests/doom_materials.cpp)
    target_compile_features(doom_materials PRIVATE cxx_std_20)
    target_include_directories(doom_materials PRIVATE include)
    add_test(NAME doom_materials COMMAND doom_materials)
    add_test(NAME shaders COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders.py")

    if(CITROGX_PICASSO)
        add_subdirectory(host)
        add_executable(pictures tests/pictures.cpp)
        target_include_directories(pictures PRIVATE src)
        target_link_libraries(pictures PRIVATE citrogx_host)
        add_test(NAME pictures COMMAND pictures)
        add_executable(dual tests/dual.cpp)
        target_link_libraries(dual PRIVATE citrogx_host)
        target_include_directories(dual PRIVATE src)
        add_test(NAME dual COMMAND dual)
        add_executable(screens tests/screens.cpp)
        target_link_libraries(screens PRIVATE citrogx_host)
        target_include_directories(screens PRIVATE src)
        add_test(NAME screens COMMAND screens)
        add_executable(n64_paths tests/n64_paths.cpp)
        target_link_libraries(n64_paths PRIVATE citrogx_host)
        add_test(NAME n64_paths COMMAND n64_paths)
        add_executable(n64_pack tests/n64_pack.cpp)
        target_link_libraries(n64_pack PRIVATE citrogx_host CitroGX::Fast3D)
        add_test(NAME n64_pack COMMAND n64_pack)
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
    OUTPUT "${shader_dir}/programs.cpp" "${shader_dir}/scene_paths.inc" "${shader_dir}/n64_paths.inc"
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

add_custom_command(
    OUTPUT "${shader_dir}/quads.inc"
    BYPRODUCTS "${shader_dir}/quads.shbin"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_dir}"
    COMMAND "${CTR_PICASSO_EXE}" -o "${shader_dir}/quads.shbin" src/shaders/quads.v.pica
    COMMAND "${CMAKE_COMMAND}" "-Dinput=${shader_dir}/quads.shbin" "-Doutput=${shader_dir}/quads.inc"
            -P tools/quad_shader.cmake
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS src/shaders/quads.v.pica tools/quad_shader.cmake
    VERBATIM
)

add_subdirectory(src/ds)
ctr_add_shader_library(citrogx_canvas src/shaders/canvas.v.pica)
dkp_add_embedded_binary_library(citrogx_canvas_bin citrogx_canvas)

ctr_add_shader_library(citrogx_raster src/shaders/raster.v.pica)
dkp_add_embedded_binary_library(citrogx_raster_bin citrogx_raster)

add_library(citrogx STATIC
    src/raster.cpp
    src/canvas.cpp
    src/quads.cpp
    "${shader_dir}/quads.inc"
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
    "${shader_dir}/scene_paths.inc" "${shader_dir}/n64_paths.inc"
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
target_link_libraries(citrogx PUBLIC CitroGX::DS ctru m PRIVATE citrogx_canvas_bin citrogx_raster_bin citrogx_snes)

option(CITROGX_SCALAR "Use the reference register, palette and uniform routines" OFF)
if(CITROGX_SCALAR)
    target_compile_definitions(citrogx_ds PUBLIC CITROGX_SCALAR=1)
endif()

option(CITROGX_HD "Build the alternate scene renderer with sunlight, lamps and visibility" ${PROJECT_IS_TOP_LEVEL})
if(CITROGX_HD)
    add_subdirectory(hd)
    if(CITROGX_SCALAR)
        target_compile_definitions(citrogx_hd PUBLIC CITROGX_SCALAR=1)
    endif()
endif()

option(CITROGX_EXAMPLE "Build the examples" ${PROJECT_IS_TOP_LEVEL})
if(CITROGX_EXAMPLE)
    if(CITROGX_HD)
        add_executable(lighting examples/lighting/main.cpp)
        target_link_libraries(lighting PRIVATE CitroGX::HD)
        ctr_create_3dsx(lighting NOSMDH)
    endif()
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
    foreach(example IN ITEMS triangle cube materials effects dual_screen quads)
        add_executable(${example} examples/${example}/main.cpp)
        target_link_libraries(${example} PRIVATE scenes)
        ctr_create_3dsx(${example} NOSMDH)
    endforeach()
    add_executable(snes_train examples/snes/main.cpp)
    target_include_directories(snes_train PRIVATE tests)
    target_link_libraries(snes_train PRIVATE CitroGX::CitroGX)
    target_compile_options(snes_train PRIVATE -Wall -Wextra)
    ctr_create_3dsx(snes_train NOSMDH)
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

option(CITROGX_RASTER_TEST "Build the dual-screen pixel test" ${PROJECT_IS_TOP_LEVEL})
if(CITROGX_RASTER_TEST)
    add_executable(raster tests/raster.c tests/rgb5.c)
    target_link_libraries(raster PRIVATE CitroGX::CitroGX)
    ctr_create_3dsx(raster NOSMDH)
    citrogx_snes_checks()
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

if(CITROGX_DEVICE_TESTS)
    foreach(bench IN ITEMS throughput throughput_scalar)
        add_executable(${bench} tests/throughput.cpp)
        target_compile_features(${bench} PRIVATE cxx_std_20)
        target_include_directories(${bench} PRIVATE include)
        target_link_libraries(${bench} PRIVATE ctru m)
        ctr_create_3dsx(${bench} NOSMDH)
    endforeach()
    target_compile_definitions(throughput_scalar PRIVATE CITROGX_SCALAR=1)
    if(CITROGX_HD)
        add_executable(ownership tests/ownership.cpp)
        target_link_libraries(ownership PRIVATE CitroGX::CitroGX CitroGX::HD)
        ctr_create_3dsx(ownership NOSMDH)
        add_executable(hd_device tests/hd_device.cpp)
        target_link_libraries(hd_device PRIVATE CitroGX::HD)
        ctr_create_3dsx(hd_device NOSMDH)
    endif()
    target_link_libraries(doom_native PRIVATE ctru m)
    ctr_create_3dsx(doom_native NOSMDH)
    add_executable(offscreen tests/offscreen.cpp)
    target_link_libraries(offscreen PRIVATE CitroGX::CitroGX)
    ctr_create_3dsx(offscreen NOSMDH)
endif()
