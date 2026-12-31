# Compile a trusted, exported Lua 5.0 shape bank for one target.
# The generated include is private to this target to permit parallel builds.
function(citrogx_lua50 target input)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown CitroGX script target ${target}")
    endif()
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    get_filename_component(input "${input}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    set(compiler "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tools/lua50_aot.py")
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/citrogx-lua50/${target}")
    set(output "${folder}/lua50_generated.inc")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${Python3_EXECUTABLE}" -IB "${compiler}" "${input}" --out "${output}"
        DEPENDS "${compiler}" "${input}"
        COMMENT "Compile the Lua 5.0 functions for ${target}"
        VERBATIM
    )
    target_sources("${target}" PRIVATE "${output}")
    target_include_directories("${target}" PRIVATE "${folder}")
endfunction()
