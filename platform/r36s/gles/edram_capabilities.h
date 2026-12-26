#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <GLES3/gl3.h>

namespace rex::graphics::gles {

struct GlesEdramCapabilities {
  bool pixel_local_storage = false;
  GLint pixel_local_storage_fast_bytes = 0;
  GLint pixel_local_storage_max_bytes = 0;
  bool arm_framebuffer_fetch = false;
  bool arm_framebuffer_fetch_mrt = false;
  bool arm_framebuffer_fetch_depth_stencil = false;
  bool ext_framebuffer_fetch = false;
  bool ext_fragment_shader_interlock = false;
  std::vector<std::string> extensions;

  // Query only the currently bound GLES context. No extension is inferred from
  // the GLES version; every optional path is based on the actual extension set.
  static GlesEdramCapabilities Query();

  // These helpers deliberately describe narrow candidates, not a complete
  // Xenos EDRAM implementation.
  bool CanUseFramebufferFetchColor(bool color0_is_unorm, bool single_sample,
                                   uint32_t color_attachment_count) const;
  bool HasPixelLocalScratch(uint32_t required_bytes_per_pixel) const;
};

}  // namespace rex::graphics::gles
