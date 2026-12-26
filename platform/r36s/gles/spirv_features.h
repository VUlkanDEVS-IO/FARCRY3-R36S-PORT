#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

#include <rex/graphics/pipeline/shader/spirv_translator.h>

#include "sdl_gles_context.h"

namespace rex::graphics::gles {

// Build the upstream Xenos -> SPIR-V feature set from the active GLES device.
// This is intentionally conservative: Mali-G31 reports no vertex-stage
// storage blocks and no fragment interlock, so neither capability is enabled.
// Fragment storage writes are only enabled when GLES reports stage resources.
inline ::rex::graphics::SpirvShaderTranslator::Features MakeGlesSpirvFeatures(
    const SdlGlesCapabilities& caps) {
  using Features = ::rex::graphics::SpirvShaderTranslator::Features;
  Features features(false);

  features.full_draw_index_uint32 = true;  // GLES 3.x supports GL_UNSIGNED_INT indices.
  features.max_storage_buffer_range = static_cast<uint32_t>(
      std::min<GLint64>(std::max<GLint64>(caps.max_storage_block_size, 0),
                       std::numeric_limits<uint32_t>::max()));

  features.vertex_pipeline_stores_and_atomics = false;
  features.fragment_stores_and_atomics =
      caps.max_fragment_storage_blocks > 0 || caps.max_fragment_image_uniforms > 0;

  // Do not advertise optional features unless a future query explicitly proves
  // support. In particular, framebuffer fetch and PLS do not imply interlock.
  features.clip_distance = false;
  features.cull_distance = false;
  features.image_view_format_swizzle = false;
  features.fragment_shader_sample_interlock = false;
  features.demote_to_helper_invocation = false;
  features.sample_rate_shading = false;
  return features;
}

}  // namespace rex::graphics::gles
