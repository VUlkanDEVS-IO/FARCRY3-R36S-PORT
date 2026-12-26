add_executable(r36s_probe r36s_probe.cpp)
target_compile_features(r36s_probe PRIVATE cxx_std_20)
target_compile_options(r36s_probe PRIVATE
    -Wall -Wextra -Wpedantic
    -fno-exceptions
)
target_link_libraries(r36s_probe PRIVATE ${CMAKE_DL_LIBS})

option(R36S_BUILD_GLES_DRAW_BRIDGE "Build the experimental GLES/Xenos draw bridge" OFF)
if(R36S_BUILD_GLES_DRAW_BRIDGE)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../upstream/fc3-nx/sdk/include/rex/graphics/primitive_processor.h")
        message(FATAL_ERROR "Initialize upstream/fc3-nx submodule before building the GLES bridge")
    endif()
    # Keep the upstream Xenos SPIR-V translator backend-neutral. Its public
    # header only needs a VulkanDevice forward declaration; Vulkan-specific
    # feature discovery remains in the Vulkan backend source file.
    set(_r36s_upstream_root "${CMAKE_CURRENT_SOURCE_DIR}/../../upstream/fc3-nx")
    set(_r36s_spirv_patch "${CMAKE_CURRENT_SOURCE_DIR}/../../patches/upstream-fc3-nx/spirv-translator-backend-neutral.patch")
    execute_process(
        COMMAND git apply --reverse --check "${_r36s_spirv_patch}"
        WORKING_DIRECTORY "${_r36s_upstream_root}"
        RESULT_VARIABLE _r36s_spirv_patch_already_applied
        OUTPUT_QUIET ERROR_QUIET
    )
    if(NOT _r36s_spirv_patch_already_applied EQUAL 0)
        execute_process(
            COMMAND git apply --check "${_r36s_spirv_patch}"
            WORKING_DIRECTORY "${_r36s_upstream_root}"
            RESULT_VARIABLE _r36s_spirv_patch_check
            OUTPUT_VARIABLE _r36s_spirv_patch_output
            ERROR_VARIABLE _r36s_spirv_patch_error
        )
        if(NOT _r36s_spirv_patch_check EQUAL 0)
            message(FATAL_ERROR "Could not apply upstream GLES shader patch: ${_r36s_spirv_patch_output}${_r36s_spirv_patch_error}")
        endif()
        execute_process(
            COMMAND git apply "${_r36s_spirv_patch}"
            WORKING_DIRECTORY "${_r36s_upstream_root}"
            RESULT_VARIABLE _r36s_spirv_patch_result
            OUTPUT_VARIABLE _r36s_spirv_patch_output
            ERROR_VARIABLE _r36s_spirv_patch_error
        )
        if(NOT _r36s_spirv_patch_result EQUAL 0)
            message(FATAL_ERROR "Could not apply upstream GLES shader patch: ${_r36s_spirv_patch_output}${_r36s_spirv_patch_error}")
        endif()
    endif()
    add_subdirectory(gles)
endif()
