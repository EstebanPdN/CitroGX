set(hd_root "${CMAKE_CURRENT_SOURCE_DIR}/../../hd")
foreach(case IN ITEMS copy_order face_visibility frustum lamp_mask lamp_window materials pause_sample
                      presentation_window receiver_clip shadow_atlas shadow_bounds shadow_decal shadow_focus shadow_history
                      shadow_indices shadow_lines shadow_soften shadow_split shadow_subject
                      sight skin_bounds techniques transparent tree_light veil)
    add_executable(hd_${case} "${case}.cpp")
    target_compile_features(hd_${case} PRIVATE cxx_std_20)
    target_include_directories(hd_${case} PRIVATE "${hd_root}/include" "${hd_root}/src" "${hd_root}/../include")
    # These generated-data checks use assert, including in Release builds.
    target_compile_options(hd_${case} PRIVATE -UNDEBUG -ffp-contract=off)
    add_test(NAME hd_${case} COMMAND hd_${case})
endforeach()
target_sources(hd_shadow_decal PRIVATE "${hd_root}/src/decal.cpp")

# The painter itself needs the tables that picasso and scene_paths.py make from the vertex programs.
if(CITROGX_PICASSO)
    set(hd_shaders "${CMAKE_CURRENT_BINARY_DIR}/shaders")
    set(hd_tools "${hd_root}/../tools/hd")
    set(hd_vertex src/shaders/scene.v.pica src/shaders/hand.v.pica)
    add_custom_command(
        OUTPUT "${hd_shaders}/scene_paths.inc"
        BYPRODUCTS "${hd_shaders}/programs.shbin" "${hd_shaders}/programs.cpp"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${hd_shaders}"
        COMMAND "${CITROGX_PICASSO}" -o "${hd_shaders}/programs.shbin" ${hd_vertex}
        COMMAND "${Python3_EXECUTABLE}" -IB "${hd_tools}/check_pica_shader.py" "${hd_shaders}/programs.shbin"
        COMMAND "${Python3_EXECUTABLE}" -IB "${hd_tools}/scene_paths.py" "${hd_shaders}"
        WORKING_DIRECTORY "${hd_root}"
        DEPENDS "${hd_root}/src/shaders/scene.v.pica" "${hd_root}/src/shaders/hand.v.pica"
                "${hd_tools}/check_pica_shader.py" "${hd_tools}/scene_paths.py"
                "${hd_tools}/../pica_shader_paths.py"
        VERBATIM)
    add_custom_target(hd_paths DEPENDS "${hd_shaders}/scene_paths.inc")
    foreach(painter IN ITEMS enhanced compact)
        add_executable(hd_pairs_${painter} pairs.cpp "${hd_root}/src/check_lists.cpp" "${hd_root}/src/painter.cpp"
                       "${hd_root}/src/painter_old.cpp" "${hd_root}/src/sunlight.cpp" "${hd_root}/../host/3ds.cpp")
        add_dependencies(hd_pairs_${painter} hd_paths)
        target_compile_features(hd_pairs_${painter} PRIVATE cxx_std_20)
        target_compile_definitions(hd_pairs_${painter} PRIVATE CITROGX_HD_CHECK_PAIRS)
        target_include_directories(hd_pairs_${painter} PRIVATE "${hd_root}/include" "${hd_root}/src"
            "${hd_root}/../include" "${hd_root}/../host" "${hd_shaders}")
        # GPU addresses have 32 bits, so the test cuts host pointers on purpose.
        target_compile_options(hd_pairs_${painter} PRIVATE -ffp-contract=off -fno-strict-aliasing -w)
        target_link_libraries(hd_pairs_${painter} PRIVATE Threads::Threads)
    endforeach()
    target_compile_definitions(hd_pairs_compact PRIVATE CITROGX_HD_PAIRS_COMPACT)
    add_test(NAME hd_pairs_compact COMMAND hd_pairs_compact 200)
    add_test(NAME hd_pairs_plain COMMAND hd_pairs_enhanced 200)
    foreach(mode IN ITEMS hd hd-packed hd-normals hd-focus quarters)
        add_test(NAME hd_pairs_${mode} COMMAND hd_pairs_enhanced 200 0 ${mode})
    endforeach()
endif()
