#pragma once

#include <cstdint>
#include <string>

#include <rex/graphics/xenos.h>

namespace rex::graphics::gles {

struct GlesVertexFetchFormat {
  xenos::VertexFormat format = xenos::VertexFormat::kUndefined;
  uint32_t used_components = 0;
  bool is_signed = false;
  bool is_integer = false;
  xenos::SignedRepeatingFractionMode signed_rf_mode =
      xenos::SignedRepeatingFractionMode::kZeroClampMinusOne;
  int32_t exp_adjust = 0;
};

// Decode the active components of one Xenos vertex attribute to canonical float4.
// Unused and format-missing components are zero; Xenos destination swizzles are
// applied later by the shader translator.
bool DecodeXenosVertexAttribute(const GlesVertexFetchFormat& format,
                                const uint8_t* source, float output[4],
                                std::string& diagnostic);

}  // namespace rex::graphics::gles
