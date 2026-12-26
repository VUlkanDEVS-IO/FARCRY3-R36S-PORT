#pragma once

#include <algorithm>
#include <cstdint>

#include "sdl_gles_context.h"
#include "shader_translator.h"

namespace rex::graphics::gles {
namespace detail {
inline uint32_t NonNegativeLimit(GLint value) {
  return static_cast<uint32_t>(std::max(value, 0));
}
}  // namespace detail

// Constructs shader-translation limits from the active context instead of
// copying generic desktop GL limits. In particular, the Mali-G31 has no vertex
// shader storage blocks or vertex image uniforms, while fragment resources are
// available. These are independent GLES stage limits.
inline GlesShaderLimits MakeGlesShaderLimits(const SdlGlesCapabilities& capabilities,
                                              bool flip_vert_y = false) {
  GlesShaderLimits limits;
  limits.uniform_buffer_bindings =
      detail::NonNegativeLimit(capabilities.max_uniform_buffer_bindings);
  limits.storage_buffer_bindings =
      detail::NonNegativeLimit(capabilities.max_combined_storage_blocks);
  limits.vertex_storage_buffer_bindings =
      detail::NonNegativeLimit(capabilities.max_vertex_storage_blocks);
  limits.fragment_storage_buffer_bindings =
      detail::NonNegativeLimit(capabilities.max_fragment_storage_blocks);
  limits.texture_units =
      detail::NonNegativeLimit(capabilities.max_combined_texture_units);
  limits.vertex_texture_units =
      detail::NonNegativeLimit(capabilities.max_vertex_texture_units);
  limits.fragment_texture_units =
      detail::NonNegativeLimit(capabilities.max_fragment_texture_units);
  limits.image_units = detail::NonNegativeLimit(capabilities.max_image_units);
  limits.vertex_image_units =
      std::min(limits.image_units,
               detail::NonNegativeLimit(capabilities.max_vertex_image_uniforms));
  limits.fragment_image_units =
      std::min(limits.image_units,
               detail::NonNegativeLimit(capabilities.max_fragment_image_uniforms));
  limits.supported_extensions = capabilities.extensions;
  limits.fixup_clipspace = true;
  limits.flip_vert_y = flip_vert_y;
  return limits;
}

}  // namespace rex::graphics::gles
