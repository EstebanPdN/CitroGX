# Generate private C++ includes before building a GZDoom port. Keep inputs
# independent of the final executable to avoid a circular build dependency.
include_guard(GLOBAL)

function(citrogx_compile_doom target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "ENGINE;MANIFEST;ARCHIVE;LAYOUT;OUT" "")
    if(NOT TARGET "${target}" OR NOT arg_ENGINE OR NOT arg_MANIFEST OR NOT arg_ARCHIVE
            OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
        message(FATAL_ERROR "Use citrogx_compile_doom(target ENGINE path MANIFEST jsonl ARCHIVE pk3 [LAYOUT json] [OUT path])")
    endif()
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    set(root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..")
    set(tools "${root}/tools/doom")
    if(NOT arg_OUT)
        set(arg_OUT "${CMAKE_CURRENT_BINARY_DIR}/${target}-native")
    endif()
    foreach(key IN ITEMS ENGINE MANIFEST ARCHIVE LAYOUT)
        if(arg_${key})
            cmake_path(ABSOLUTE_PATH arg_${key} NORMALIZE)
        endif()
    endforeach()
    cmake_path(ABSOLUTE_PATH arg_OUT BASE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" NORMALIZE)
    set(layout_args "")
    if(arg_LAYOUT)
        set(layout_args --layout "${arg_LAYOUT}")
    endif()
    set(outputs "${arg_OUT}/lod_zs_native.inc" "${arg_OUT}/lod_acs_native.inc"
        "${arg_OUT}/doom-coverage.json")
    add_custom_command(OUTPUT ${outputs}
        COMMAND "${Python3_EXECUTABLE}" -IB "${tools}/compile.py"
            --engine "${arg_ENGINE}" --manifest "${arg_MANIFEST}" --archive "${arg_ARCHIVE}"
            ${layout_args} --out "${arg_OUT}"
        DEPENDS "${tools}/compile.py" "${tools}/zscript.py" "${tools}/acs.py"
            "${arg_ENGINE}/src/common/scripting/vm/vmops.h"
            "${arg_ENGINE}/src/common/scripting/vm/vmexec.h"
            "${arg_ENGINE}/src/playsim/p_acs.cpp"
            "${arg_MANIFEST}" "${arg_ARCHIVE}" ${arg_LAYOUT}
        VERBATIM)
    add_custom_target(${target}_native_scripts DEPENDS ${outputs})
    add_dependencies("${target}" ${target}_native_scripts)
    target_compile_features("${target}" PRIVATE cxx_std_17)
    target_include_directories("${target}" PRIVATE "${root}/include" "${arg_OUT}")
endfunction()
