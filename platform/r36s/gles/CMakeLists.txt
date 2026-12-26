include(FetchContent)

# Pinned Khronos SPIRV-Cross release. Build only the static GLSL backend needed
# to translate upstream Xenos SPIR-V into GLES 3.2 shader source.
set(SPIRV_CROSS_STATIC ON CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SHARED OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_CLI OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_GLSL ON CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_MSL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_CPP OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_REFLECT OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_C_API OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_UTIL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SKIP_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(
    spirv_cross
    GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
    GIT_TAG f11ba9f0b21ba8fc15153d50a2a1ae31ab1cf8f7
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(spirv_cross)

# GLES draw bridge and shader translation against upstream Xenos primitives.
add_library(r36s_xenos_gles_draw OBJECT
    draw_bridge.cpp
    primitive_processor.cpp
    shared_memory.cpp
    shader_translator.cpp
)
target_compile_features(r36s_xenos_gles_draw PRIVATE cxx_std_23)
target_include_directories(r36s_xenos_gles_draw PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
)
target_compile_options(r36s_xenos_gles_draw PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(r36s_xenos_gles_draw PRIVATE spirv-cross-glsl)
