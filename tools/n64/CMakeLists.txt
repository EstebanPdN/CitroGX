# This is a build tool. Keep all source command handling off the console.
if(NINTENDO_3DS)
    message(FATAL_ERROR "Build the Fast3D converter with the host toolchain")
endif()
add_library(citrogx_fast3d STATIC fast3d.cpp materials.cpp textures.cpp pack.cpp)
add_library(CitroGX::Fast3D ALIAS citrogx_fast3d)
target_compile_features(citrogx_fast3d PUBLIC cxx_std_20)
target_include_directories(citrogx_fast3d PUBLIC . ../../include)
target_compile_options(citrogx_fast3d PRIVATE -Wall -Wextra)
