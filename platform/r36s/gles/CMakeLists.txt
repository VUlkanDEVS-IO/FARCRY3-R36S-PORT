# GLES draw bridge: compiled against the upstream Xenos PrimitiveProcessor.
# This target is intentionally an object library; the concrete GLES command
# processor owns GL context, vertex/shader state and index-buffer residency.
add_library(r36s_xenos_gles_draw OBJECT
    draw_bridge.cpp
    primitive_processor.cpp
    shared_memory.cpp
)
# Upstream SDK headers use std::endian (C++20) and std::byteswap (C++23). GCC 14 supplies the required C++23 library API.
target_compile_features(r36s_xenos_gles_draw PRIVATE cxx_std_23)
target_include_directories(r36s_xenos_gles_draw PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
)
target_compile_options(r36s_xenos_gles_draw PRIVATE -Wall -Wextra -Wpedantic)
