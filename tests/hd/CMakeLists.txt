set(hd_root "${CMAKE_CURRENT_SOURCE_DIR}/../../hd")
foreach(case IN ITEMS face_visibility frustum lamp_mask lamp_window materials pause_sample
                      shadow_atlas shadow_bounds shadow_decal shadow_focus shadow_history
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
