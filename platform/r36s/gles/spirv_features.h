#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

#include <rex/graphics/pipeline/shader/spirv_translator.h>

#include "sdl_gles_context.h"

namespace rex::graphics::gles {

struct GlesSpirvFeatureConfiguration {
  uint32_t max_storage_buffer_range = 0;
  bool full_draw_index_uint32 = true;
  bool vertex_pipeline_stores_and_atomics = false;
  bool fragment_stores_and_atomics = false;
  bool fragment_shader_sample_interlock = false;
  bool clip_distance = false;
  bool cull_distance = false;
  bool image_view_format_swizzle = false;
  bool demote_to_helper_invocation = false;
  bool sample_rate_shading = false;
};

// Produce backend-neutral translator capabilities from the queried GLES
// device. No Vulkan extension is inferred from PLS or framebuffer-fetch support.
inline GlesSpirvFeatureConfiguration MakeGlesSpirvFeatureConfiguration(
    const SdlGlesCapabilities& caps) {
  GlesSpirvFeatureConfiguration result;
  result.full_draw_index_uint32 = true;
  result.max_storage_buffer_range = static_cast<uint32_t>(
      std::min<GLint64>(std::max<GLint64>(caps.max_storage_block_size, 0),
                       std::numeric_limits<uint32_t>::max()));
  result.vertex_pipeline_stores_and_atomics = false;
  result.fragment_stores_and_atomics =
      caps.max_fragment_storage_blocks > 0 || caps.max_fragment_image_uniforms > 0;
  result.fragment_shader_sample_interlock = false;
  result.clip_distance = false;
  result.cull_distance = false;
  result.image_view_format_swizzle = false;
  result.demote_to_helper_invocation = false;
  result.sample_rate_shading = false;
  return result;
}

inline void ApplyGlesSpirvFeatureConfiguration(
    const GlesSpirvFeatureConfiguration& config,
    ::rex::graphics::SpirvShaderTranslator::Features& features) {
  features.max_storage_buffer_range = config.max_storage_buffer_range;
  features.full_draw_index_uint32 = config.full_draw_index_uint32;
  features.vertex_pipeline_stores_and_atomics =
      config.vertex_pipeline_stores_and_atomics;
  features.fragment_stores_and_atomics = config.fragment_stores_and_atomics;
  features.fragment_shader_sample_interlock =
      config.fragment_shader_sample_interlock;
  features.clip_distance = config.clip_distance;
  features.cull_distance = config.cull_distance;
  features.image_view_format_swizzle = config.image_view_format_swizzle;
  features.demote_to_helper_invocation = config.demote_to_helper_invocation;
  features.sample_rate_shading = config.sample_rate_shading;
}

}  // namespace rex::graphics::gles
