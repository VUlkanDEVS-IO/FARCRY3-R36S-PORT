if(NOT DEFINED R36S_UPSTREAM_SOURCE_DIR OR
   NOT EXISTS "${R36S_UPSTREAM_SOURCE_DIR}/sdk/include/rex/graphics/pipeline/shader/spirv_translator.h")
    message(FATAL_ERROR "R36S_UPSTREAM_SOURCE_DIR does not point to the pinned fc3-nx checkout")
endif()

set(_header "${R36S_UPSTREAM_SOURCE_DIR}/sdk/include/rex/graphics/pipeline/shader/spirv_translator.h")
file(READ "${_header}" _header_text)
set(_vulkan_include "#include <rex/ui/vulkan/device.h>")
string(FIND "${_header_text}" "${_vulkan_include}" _vulkan_include_pos)
if(NOT _vulkan_include_pos EQUAL -1)
    string(REPLACE "${_vulkan_include}"
        "namespace rex::ui::vulkan {\nclass VulkanDevice;\n}"
        _header_text "${_header_text}")
    file(WRITE "${_header}" "${_header_text}")
else()
    string(FIND "${_header_text}" "class VulkanDevice;" _forward_decl_pos)
    if(_forward_decl_pos EQUAL -1)
        message(FATAL_ERROR "Unexpected upstream spirv_translator.h; Vulkan forward declaration patch cannot be applied")
    endif()
endif()

set(_translator_cpp "${R36S_UPSTREAM_SOURCE_DIR}/sdk/src/graphics/pipeline/shader/spirv_translator.cpp")
file(READ "${_translator_cpp}" _translator_text)
set(_vulkan_constructor [==[
SpirvShaderTranslator::Features::Features(const ui::vulkan::VulkanDevice* const vulkan_device)
    : max_storage_buffer_range(vulkan_device->properties().maxStorageBufferRange),
      full_draw_index_uint32(vulkan_device->properties().fullDrawIndexUint32),
      vertex_pipeline_stores_and_atomics(
          vulkan_device->properties().vertexPipelineStoresAndAtomics),
      fragment_stores_and_atomics(vulkan_device->properties().fragmentStoresAndAtomics),
      clip_distance(vulkan_device->properties().shaderClipDistance),
      cull_distance(vulkan_device->properties().shaderCullDistance),
      image_view_format_swizzle(vulkan_device->properties().imageViewFormatSwizzle),
      signed_zero_inf_nan_preserve_float32(
          vulkan_device->properties().shaderSignedZeroInfNanPreserveFloat32),
      denorm_flush_to_zero_float32(vulkan_device->properties().shaderDenormFlushToZeroFloat32),
      rounding_mode_rte_float32(vulkan_device->properties().shaderRoundingModeRTEFloat32),
      fragment_shader_sample_interlock(vulkan_device->properties().fragmentShaderSampleInterlock),
      demote_to_helper_invocation(vulkan_device->properties().shaderDemoteToHelperInvocation),
      sample_rate_shading(vulkan_device->properties().sampleRateShading) {
  const uint32_t vulkan_api_version = vulkan_device->properties().apiVersion;
  if (vulkan_api_version >= VK_MAKE_API_VERSION(0, 1, 2, 0)) {
    spirv_version = spv::Spv_1_5;
  } else if (vulkan_device->extensions().ext_1_2_KHR_spirv_1_4) {
    spirv_version = spv::Spv_1_4;
  } else if (vulkan_api_version >= VK_MAKE_API_VERSION(0, 1, 1, 0)) {
    spirv_version = spv::Spv_1_3;
  } else {
    spirv_version = spv::Spv_1_0;
  }
}
]==])
string(FIND "${_translator_text}" "SpirvShaderTranslator::Features::Features(const ui::vulkan::VulkanDevice* const vulkan_device)" _constructor_pos)
if(NOT _constructor_pos EQUAL -1)
    string(REPLACE "${_vulkan_constructor}" "" _translator_text "${_translator_text}")
    string(FIND "${_translator_text}" "SpirvShaderTranslator::Features::Features(const ui::vulkan::VulkanDevice* const vulkan_device)" _constructor_still_present)
    if(NOT _constructor_still_present EQUAL -1)
        message(FATAL_ERROR "Could not isolate Vulkan Features constructor from the Xenos SPIR-V translator core")
    endif()
    file(WRITE "${_translator_cpp}" "${_translator_text}")
endif()

set(_vulkan_features_source "${R36S_UPSTREAM_SOURCE_DIR}/sdk/src/graphics/vulkan/spirv_translator_vulkan_features.cpp")
if(NOT EXISTS "${_vulkan_features_source}")
    configure_file(
        "${CMAKE_CURRENT_LIST_DIR}/../patches/upstream-fc3-nx/spirv_translator_vulkan_features.cpp"
        "${_vulkan_features_source}"
        COPYONLY
    )
endif()

set(_graphics_cmake "${R36S_UPSTREAM_SOURCE_DIR}/sdk/src/graphics/CMakeLists.txt")
file(READ "${_graphics_cmake}" _graphics_cmake_text)
string(FIND "${_graphics_cmake_text}" "vulkan/spirv_translator_vulkan_features.cpp" _vulkan_source_added)
if(_vulkan_source_added EQUAL -1)
    set(_vulkan_source_anchor "    vulkan/texture_cache.cpp\n)")
    string(FIND "${_graphics_cmake_text}" "${_vulkan_source_anchor}" _vulkan_source_anchor_pos)
    if(_vulkan_source_anchor_pos EQUAL -1)
        message(FATAL_ERROR "Unexpected upstream graphics CMake source list; cannot isolate Vulkan-only SPIR-V features")
    endif()
    string(REPLACE "${_vulkan_source_anchor}"
        "    vulkan/texture_cache.cpp\n    vulkan/spirv_translator_vulkan_features.cpp\n)"
        _graphics_cmake_text "${_graphics_cmake_text}")
    file(WRITE "${_graphics_cmake}" "${_graphics_cmake_text}")

# Add a backend-neutral SDL surface. GLES presenters bind an SDL_Window directly
# and must not require platform-specific X11/Wayland handles.
set(_surface_header "${R36S_UPSTREAM_SOURCE_DIR}/sdk/include/rex/ui/surface.h")
file(READ "${_surface_header}" _surface_text)
string(FIND "${_surface_text}" "kTypeIndex_SdlWindow" _sdl_type_index)
if(_sdl_type_index EQUAL -1)
    string(REPLACE
        "    kTypeIndex_ViNWindow,\n  };"
        "    kTypeIndex_ViNWindow,\n    kTypeIndex_SdlWindow,\n  };"
        _surface_text "${_surface_text}")
    string(REPLACE
        "    kTypeFlag_ViNWindow = TypeFlags(1) << kTypeIndex_ViNWindow,\n  };"
        "    kTypeFlag_ViNWindow = TypeFlags(1) << kTypeIndex_ViNWindow,\n    kTypeFlag_SdlWindow = TypeFlags(1) << kTypeIndex_SdlWindow,\n  };"
        _surface_text "${_surface_text}")
    file(WRITE "${_surface_header}" "${_surface_text}")
endif()

set(_window_sdl_cpp "${R36S_UPSTREAM_SOURCE_DIR}/sdk/src/ui/window_sdl.cpp")
file(READ "${_window_sdl_cpp}" _window_sdl_text)
if(NOT _window_sdl_text MATCHES "rex/ui/surface_sdl.h")
    string(REPLACE
        "#include <rex/ui/window_sdl.h>\n"
        "#include <rex/ui/window_sdl.h>\n#include <rex/ui/surface_sdl.h>\n"
        _window_sdl_text "${_window_sdl_text}")
endif()
set(_sdl_surface_creation_anchor [==[
std::unique_ptr<Surface> WindowSDL::CreateSurfaceImpl(Surface::TypeFlags allowed_types) {
  if (!sdl_window_) {
    return nullptr;
  }
]==])
string(FIND "${_window_sdl_text}" "kTypeFlag_SdlWindow" _sdl_surface_creation_added)
if(_sdl_surface_creation_added EQUAL -1)
    string(FIND "${_window_sdl_text}" "${_sdl_surface_creation_anchor}" _sdl_surface_creation_anchor_pos)
    if(_sdl_surface_creation_anchor_pos EQUAL -1)
        message(FATAL_ERROR "Unexpected upstream WindowSDL::CreateSurfaceImpl; SDL surface cannot be added")
    endif()
    string(REPLACE "${_sdl_surface_creation_anchor}"
        "${_sdl_surface_creation_anchor}\n  if (allowed_types & Surface::kTypeFlag_SdlWindow) {\n    return std::make_unique<SdlWindowSurface>(sdl_window_);\n  }\n"
        _window_sdl_text "${_window_sdl_text}")
endif()
file(WRITE "${_window_sdl_cpp}" "${_window_sdl_text}")

set(_sdl_surface_header "${R36S_UPSTREAM_SOURCE_DIR}/sdk/include/rex/ui/surface_sdl.h")
if(NOT EXISTS "${_sdl_surface_header}")
    configure_file(
        "${CMAKE_CURRENT_LIST_DIR}/../patches/upstream-fc3-nx/surface_sdl.h"
        "${_sdl_surface_header}"
        COPYONLY
    )
endif()
endif()
