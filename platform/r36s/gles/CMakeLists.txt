include(FetchContent)

# EGL/GLES provider used by the runtime GPU worker. It currently supports a
# real headless GLES 3.2 context; surface presentation remains explicitly gated.
find_package(PkgConfig REQUIRED)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl)
pkg_check_modules(GLESV2 REQUIRED IMPORTED_TARGET glesv2)
add_library(r36s_gles_egl_provider STATIC egl_provider.cpp)
target_compile_features(r36s_gles_egl_provider PUBLIC cxx_std_23)
target_include_directories(r36s_gles_egl_provider PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
)
target_compile_options(r36s_gles_egl_provider PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(r36s_gles_egl_provider PUBLIC PkgConfig::EGL PkgConfig::GLESV2)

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
)
FetchContent_MakeAvailable(spirv_cross)

# The upstream Xenos translator includes glslang's internal SPIRV/SpvBuilder.h.
# Ubuntu's packaged development headers do not consistently install this
# private header, so fetch the matching source headers without building glslang.
FetchContent_Declare(
    r36s_glslang_headers
    GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
    GIT_TAG e8dd0b6903b34f1879520b444634c75ea2deedf5
    GIT_SHALLOW FALSE
)
FetchContent_GetProperties(r36s_glslang_headers)
if(NOT r36s_glslang_headers_POPULATED)
    FetchContent_Populate(r36s_glslang_headers)
endif()
set(R36S_GLSLANG_SPIRV_INCLUDE_DIR ${r36s_glslang_headers_SOURCE_DIR})

# Standalone shader translator so its SPIR-V -> GLSL path can be unit-tested.
add_library(r36s_gles_shader_translator STATIC shader_translator.cpp)
target_compile_features(r36s_gles_shader_translator PUBLIC cxx_std_23)
target_include_directories(r36s_gles_shader_translator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(r36s_gles_shader_translator PUBLIC spirv-cross-glsl)

# Xenos primitive/index/memory adapters used by the eventual GLES command processor.
add_library(r36s_xenos_gles_draw OBJECT
    draw_bridge.cpp
    primitive_processor.cpp
    shared_memory.cpp
    vertex_fetch.cpp
    vertex_fetch_decode.cpp
    edram_capabilities.cpp
    xenos_shader_pipeline.cpp
    xenos_shader_runtime.cpp
)
target_compile_features(r36s_xenos_gles_draw PRIVATE cxx_std_23)
target_include_directories(r36s_xenos_gles_draw PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/renderdoc
    ${R36S_GLSLANG_SPIRV_INCLUDE_DIR}
)
target_compile_options(r36s_xenos_gles_draw PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(r36s_xenos_gles_draw PRIVATE r36s_gles_shader_translator)

# Host-only translation regression test. Cross builds compile the library for
# AArch64 but never try to execute a target binary on the runner.
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(r36s_gles_vertex_fetch_decode_test
        tests/vertex_fetch_decode_test.cpp
        vertex_fetch_decode.cpp
    )
    target_compile_features(r36s_gles_vertex_fetch_decode_test PRIVATE cxx_std_23)
    target_include_directories(r36s_gles_vertex_fetch_decode_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
    )
    target_compile_options(r36s_gles_vertex_fetch_decode_test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME r36s_gles_vertex_fetch_decode COMMAND r36s_gles_vertex_fetch_decode_test)

    find_program(GLSLANG_VALIDATOR glslangValidator)
    if(GLSLANG_VALIDATOR)
        set(SPIRV_VERTEX_FIXTURE ${CMAKE_CURRENT_BINARY_DIR}/tests/basic_vertex.spv)
        set(SPIRV_FRAGMENT_FIXTURE ${CMAKE_CURRENT_BINARY_DIR}/tests/basic_fragment.spv)
        set(SPIRV_VERTEX_IMAGE_FIXTURE ${CMAKE_CURRENT_BINARY_DIR}/tests/storage_image_vertex.spv)
        set(SPIRV_FRAGMENT_IMAGE_FIXTURE ${CMAKE_CURRENT_BINARY_DIR}/tests/storage_image_fragment.spv)
        add_custom_command(
            OUTPUT ${SPIRV_VERTEX_FIXTURE}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/tests
            COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.1 -S vert
                    -o ${SPIRV_VERTEX_FIXTURE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/basic_vertex.vert
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/basic_vertex.vert
            VERBATIM
        )
        add_custom_command(
            OUTPUT ${SPIRV_FRAGMENT_FIXTURE}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/tests
            COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.1 -S frag
                    -o ${SPIRV_FRAGMENT_FIXTURE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/basic_fragment.frag
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/basic_fragment.frag
            VERBATIM
        )
        add_custom_command(
            OUTPUT ${SPIRV_VERTEX_IMAGE_FIXTURE}
            COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.1 -S vert
                    -o ${SPIRV_VERTEX_IMAGE_FIXTURE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/storage_image_vertex.vert
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/storage_image_vertex.vert
            VERBATIM
        )
        add_custom_command(
            OUTPUT ${SPIRV_FRAGMENT_IMAGE_FIXTURE}
            COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.1 -S frag
                    -o ${SPIRV_FRAGMENT_IMAGE_FIXTURE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/storage_image_fragment.frag
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/storage_image_fragment.frag
            VERBATIM
        )
        add_custom_target(r36s_gles_shader_fixture DEPENDS
            ${SPIRV_VERTEX_FIXTURE} ${SPIRV_FRAGMENT_FIXTURE}
            ${SPIRV_VERTEX_IMAGE_FIXTURE} ${SPIRV_FRAGMENT_IMAGE_FIXTURE})
        add_executable(r36s_gles_shader_translator_test tests/shader_translator_test.cpp)
        target_compile_features(r36s_gles_shader_translator_test PRIVATE cxx_std_23)
        target_include_directories(r36s_gles_shader_translator_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(r36s_gles_shader_translator_test PRIVATE r36s_gles_shader_translator)
        add_dependencies(r36s_gles_shader_translator_test r36s_gles_shader_fixture)
        add_test(NAME r36s_gles_shader_translator
                 COMMAND r36s_gles_shader_translator_test ${SPIRV_VERTEX_FIXTURE} ${SPIRV_FRAGMENT_FIXTURE}
                         ${SPIRV_VERTEX_IMAGE_FIXTURE} ${SPIRV_FRAGMENT_IMAGE_FIXTURE})
    endif()
endif()

# SDL3 OpenGL ES context foundation. This is intentionally independent from
# window/provider integration; the latter will add SDL_WINDOW_OPENGL and surface
# ownership to the runtime's SDL window layer.
option(R36S_BUILD_SDL_GLES_CONTEXT "Build the SDL3 OpenGL ES 3.2 context layer" OFF)
if(R36S_BUILD_SDL_GLES_CONTEXT)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_VIDEO ON CACHE BOOL "" FORCE)
    set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
    set(SDL_DUMMYVIDEO ON CACHE BOOL "" FORCE)
    set(SDL_X11 OFF CACHE BOOL "" FORCE)
    set(SDL_WAYLAND OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
    set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
    set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
    set(SDL_RENDER OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.2.10
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(SDL3)

    find_library(R36S_GLESV2_LIBRARY NAMES GLESv2 REQUIRED)
    find_library(R36S_EGL_LIBRARY NAMES EGL REQUIRED)

    add_library(r36s_sdl_gles_context OBJECT sdl_gles_context.cpp sdl_gles_context_group.cpp shader_program.cpp)
    target_compile_features(r36s_sdl_gles_context PRIVATE cxx_std_23)
    target_include_directories(r36s_sdl_gles_context PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
    )
    target_link_libraries(r36s_sdl_gles_context PUBLIC SDL3::SDL3 ${R36S_GLESV2_LIBRARY} r36s_gles_shader_translator)
    target_compile_options(r36s_sdl_gles_context PRIVATE -Wall -Wextra -Wpedantic)

    if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
        add_executable(r36s_gles_version_test tests/gles_version_test.cpp)
        target_compile_features(r36s_gles_version_test PRIVATE cxx_std_23)
        add_test(NAME r36s_gles_version COMMAND r36s_gles_version_test)

        add_executable(r36s_gles_limits_test tests/gles_limits_test.cpp)
        target_compile_features(r36s_gles_limits_test PRIVATE cxx_std_23)
        target_include_directories(r36s_gles_limits_test PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/renderdoc
            ${R36S_GLSLANG_SPIRV_INCLUDE_DIR}
        )
        target_link_libraries(r36s_gles_limits_test PRIVATE SDL3::SDL3 r36s_gles_shader_translator)
        add_test(NAME r36s_gles_limits COMMAND r36s_gles_limits_test)

        add_executable(r36s_gles_shader_program_test tests/gles_shader_program_test.cpp)
        target_compile_features(r36s_gles_shader_program_test PRIVATE cxx_std_23)
        target_include_directories(r36s_gles_shader_program_test PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/../../../upstream/fc3-nx/sdk/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/renderdoc
            ${R36S_GLSLANG_SPIRV_INCLUDE_DIR}
        )
        target_sources(r36s_gles_shader_program_test PRIVATE xenos_shader_pipeline.cpp)
        target_link_libraries(r36s_gles_shader_program_test PRIVATE
            r36s_sdl_gles_context r36s_gles_shader_translator
            ${R36S_EGL_LIBRARY} ${R36S_GLESV2_LIBRARY})
        add_dependencies(r36s_gles_shader_program_test r36s_gles_shader_fixture)
        add_test(NAME r36s_gles_shader_program
                 COMMAND r36s_gles_shader_program_test
                         ${SPIRV_VERTEX_FIXTURE} ${SPIRV_FRAGMENT_FIXTURE})
        set_tests_properties(r36s_gles_shader_program PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "EGL_PLATFORM=surfaceless;LIBGL_ALWAYS_SOFTWARE=1")
    endif()
endif()
