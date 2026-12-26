#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <spirv.hpp>

namespace rex::graphics::gles {

enum class GlesShaderResourceKind : uint8_t {
  kUniformBuffer,
  kStorageBuffer,
  kSampledImage,
  kStorageImage,
};

struct GlesShaderBinding {
  GlesShaderResourceKind kind;
  std::string name;
  uint32_t descriptor_set = 0;
  uint32_t source_binding = 0;
  uint32_t gl_binding = 0;
};

struct GlesShaderLimits {
  uint32_t uniform_buffer_bindings = 0;
  uint32_t storage_buffer_bindings = 0;
  uint32_t vertex_storage_buffer_bindings = 0;
  uint32_t fragment_storage_buffer_bindings = 0;
  // Aggregate limits are retained for total-program validation. Per-stage
  // limits govern binding assignment for each translated module.
  uint32_t texture_units = 0;
  uint32_t vertex_texture_units = 0;
  uint32_t fragment_texture_units = 0;
  uint32_t image_units = 0;
  uint32_t vertex_image_units = 0;
  uint32_t fragment_image_units = 0;
  std::vector<std::string> supported_extensions;
  bool fixup_clipspace = true;
  bool flip_vert_y = false;
};

struct GlesTranslatedShader {
  std::string source;
  std::vector<std::string> required_extensions;
  std::vector<GlesShaderBinding> bindings;
};

class GlesShaderTranslator final {
 public:
  // Converts one upstream Xenos SPIR-V entry point to GLSL ES 3.20. The
  // supplied limits/extensions must come from the active R36S GLES context.
  // This performs translation and binding remapping only; GL compile/link is
  // owned by the shader cache/program layer.
  bool Translate(std::span<const uint32_t> spirv, spv::ExecutionModel expected_stage,
                 const GlesShaderLimits& limits, GlesTranslatedShader& output,
                 std::string& diagnostic) const;
};

}  // namespace rex::graphics::gles
