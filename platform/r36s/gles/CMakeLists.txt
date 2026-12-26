# GLES draw bridge: compiled against the upstream Xenos PrimitiveProcessor.
# This target is intentionally an object library; the concrete GLES command
# processor owns GL context, vertex/shader state and index-buffer residency.
add_library(r36s_xenos_gles_draw OBJECT
    draw_bridge.cpp
)
# Upstream shader headers use std::endian (C++20).
target_compile_features(r36s_xenos_gles_draw PRIVATE cxx_std_20)
target_include_directories(r36s_xenos_gles_draw PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
)
target_compile_options(r36s_xenos_gles_draw PRIVATE -Wall -Wextra -Wpedantic)
