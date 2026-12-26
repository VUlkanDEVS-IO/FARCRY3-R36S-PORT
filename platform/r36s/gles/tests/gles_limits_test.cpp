#include <iostream>
#include <string>

#include "../shader_limits.h"

namespace {
bool Check(bool value, const char* message) {
  if (value) return true;
  std::cerr << message << '\n';
  return false;
}
}

int main() {
  rex::graphics::gles::SdlGlesCapabilities caps;
  caps.max_uniform_buffer_bindings = 72;
  caps.max_combined_storage_blocks = 35;
  caps.max_vertex_storage_blocks = 0;
  caps.max_fragment_storage_blocks = 35;
  caps.max_vertex_texture_units = 16;
  caps.max_fragment_texture_units = 16;
  caps.max_combined_texture_units = 96;
  caps.max_image_units = 8;
  caps.max_vertex_image_uniforms = 0;
  caps.max_fragment_image_uniforms = 8;
  caps.extensions = {
      "GL_EXT_shader_pixel_local_storage",
      "GL_ARM_shader_framebuffer_fetch",
      "GL_OES_shader_image_atomic"};

  const auto limits = rex::graphics::gles::MakeGlesShaderLimits(caps);
  if (!Check(limits.uniform_buffer_bindings == 72, "UBO binding limit was not propagated") ||
      !Check(limits.storage_buffer_bindings == 35, "combined SSBO limit was not propagated") ||
      !Check(limits.vertex_storage_buffer_bindings == 0,
             "vertex SSBO limit must remain zero") ||
      !Check(limits.fragment_storage_buffer_bindings == 35,
             "fragment SSBO limit was not propagated") ||
      !Check(limits.texture_units == 96, "combined texture limit was not propagated") ||
      !Check(limits.vertex_texture_units == 16, "vertex texture limit was not propagated") ||
      !Check(limits.fragment_texture_units == 16,
             "fragment texture limit was not propagated") ||
      !Check(limits.image_units == 8, "combined image limit was not propagated") ||
      !Check(limits.vertex_image_units == 0, "vertex image limit must remain zero") ||
      !Check(limits.fragment_image_units == 8, "fragment image limit was not propagated") ||
      !Check(limits.supported_extensions.size() == 3,
             "supported GLES extensions were not copied")) {
    return 1;
  }
  if (!Check(std::find(limits.supported_extensions.begin(), limits.supported_extensions.end(),
                       "GL_EXT_shader_pixel_local_storage") !=
                 limits.supported_extensions.end(),
             "pixel-local-storage extension is missing")) {
    return 1;
  }
  return 0;
}
