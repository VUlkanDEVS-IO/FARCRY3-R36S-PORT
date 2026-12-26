#include "edram_capabilities.h"

#include <algorithm>
#include <limits>
#include <string>

namespace rex::graphics::gles {
namespace {

constexpr GLenum kMaxShaderPixelLocalStorageFastSizeEXT = 0x8F63;
constexpr GLenum kMaxShaderPixelLocalStorageSizeEXT = 0x8F67;
constexpr GLenum kFragmentShaderFramebufferFetchMrtARM = 0x8F66;

bool HasExtension(const std::vector<std::string>& extensions, const char* name) {
  return std::find(extensions.begin(), extensions.end(), name) != extensions.end();
}

}  // namespace

GlesEdramCapabilities GlesEdramCapabilities::Query() {
  GlesEdramCapabilities result;
  GLint extension_count = 0;
  glGetIntegerv(GL_NUM_EXTENSIONS, &extension_count);
  if (glGetError() != GL_NO_ERROR || extension_count < 0) {
    return result;
  }

  result.extensions.reserve(static_cast<size_t>(extension_count));
  for (GLint i = 0; i < extension_count; ++i) {
    const auto* extension =
        reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
    if (extension) {
      result.extensions.emplace_back(extension);
    }
  }

  result.pixel_local_storage =
      HasExtension(result.extensions, "GL_EXT_shader_pixel_local_storage");
  result.arm_framebuffer_fetch =
      HasExtension(result.extensions, "GL_ARM_shader_framebuffer_fetch");
  result.arm_framebuffer_fetch_depth_stencil =
      HasExtension(result.extensions, "GL_ARM_shader_framebuffer_fetch_depth_stencil");
  result.ext_framebuffer_fetch =
      HasExtension(result.extensions, "GL_EXT_shader_framebuffer_fetch");
  result.ext_fragment_shader_interlock =
      HasExtension(result.extensions, "GL_EXT_fragment_shader_interlock") ||
      HasExtension(result.extensions, "GL_NV_fragment_shader_interlock") ||
      HasExtension(result.extensions, "GL_ARB_fragment_shader_interlock");

  if (result.pixel_local_storage) {
    glGetIntegerv(kMaxShaderPixelLocalStorageFastSizeEXT,
                  &result.pixel_local_storage_fast_bytes);
    glGetIntegerv(kMaxShaderPixelLocalStorageSizeEXT,
                  &result.pixel_local_storage_max_bytes);
    if (glGetError() != GL_NO_ERROR) {
      result.pixel_local_storage_fast_bytes = 0;
      result.pixel_local_storage_max_bytes = 0;
    }
  }

  if (result.arm_framebuffer_fetch) {
    GLboolean mrt = GL_FALSE;
    glGetBooleanv(kFragmentShaderFramebufferFetchMrtARM, &mrt);
    result.arm_framebuffer_fetch_mrt = mrt == GL_TRUE && glGetError() == GL_NO_ERROR;
  }
  return result;
}

bool GlesEdramCapabilities::CanUseFramebufferFetchColor(
    bool color0_is_unorm, bool single_sample, uint32_t color_attachment_count) const {
  if (!arm_framebuffer_fetch || !color0_is_unorm || !single_sample) {
    return false;
  }
  if (color_attachment_count > 1 && !arm_framebuffer_fetch_mrt) {
    return false;
  }
  return color_attachment_count != 0;
}

bool GlesEdramCapabilities::HasPixelLocalScratch(uint32_t required_bytes_per_pixel) const {
  return pixel_local_storage && required_bytes_per_pixel != 0 &&
         required_bytes_per_pixel <= static_cast<uint32_t>(std::numeric_limits<GLint>::max()) &&
         pixel_local_storage_max_bytes >= static_cast<GLint>(required_bytes_per_pixel);
}

}  // namespace rex::graphics::gles
