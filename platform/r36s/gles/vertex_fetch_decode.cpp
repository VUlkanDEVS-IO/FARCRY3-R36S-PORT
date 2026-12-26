#include "vertex_fetch_decode.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace rex::graphics::gles {
namespace {

uint32_t ReadU32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

uint16_t ReadU16(const uint8_t* p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}

int32_t SignExtend(uint32_t value, uint32_t width) {
  if (width == 32) {
    return static_cast<int32_t>(value);
  }
  const uint32_t sign = UINT32_C(1) << (width - 1);
  const uint32_t mask = (UINT32_C(1) << width) - 1;
  value &= mask;
  return static_cast<int32_t>((value ^ sign) - sign);
}

float HalfToFloat(uint16_t half) {
  const uint32_t sign = uint32_t(half & 0x8000u) << 16;
  uint32_t exponent = (half >> 10) & 0x1Fu;
  uint32_t mantissa = half & 0x03FFu;
  uint32_t bits = 0;
  if (exponent == 0) {
    if (!mantissa) {
      bits = sign;
    } else {
      int shift = 0;
      while ((mantissa & 0x0400u) == 0) {
        mantissa <<= 1;
        ++shift;
      }
      mantissa &= 0x03FFu;
      const uint32_t float_exponent = uint32_t(127 - 15 + 1 - shift);
      bits = sign | (float_exponent << 23) | (mantissa << 13);
    }
  } else if (exponent == 0x1Fu) {
    bits = sign | 0x7F800000u | (mantissa << 13);
  } else {
    bits = sign | ((exponent + 112u) << 23) | (mantissa << 13);
  }
  return std::bit_cast<float>(bits);
}

float DecodeIntegerComponent(uint32_t raw, uint32_t width, bool is_signed,
                             bool is_integer, xenos::SignedRepeatingFractionMode mode) {
  if (is_signed) {
    const int32_t value = SignExtend(raw, width);
    if (is_integer) {
      return static_cast<float>(value);
    }
    const float converted = static_cast<float>(value);
    const float scale = width == 32
                            ? (mode == xenos::SignedRepeatingFractionMode::kNoZero
                                   ? 2147483647.5f
                                   : 2147483647.0f)
                            : static_cast<float>((UINT32_C(1) << (width - 1)) - 1) +
                                  (mode == xenos::SignedRepeatingFractionMode::kNoZero ? 0.5f : 0.0f);
    float result = converted / scale;
    if (mode == xenos::SignedRepeatingFractionMode::kNoZero) {
      result += 0.5f / scale;
    } else {
      result = std::max(result, -1.0f);
    }
    return result;
  }
  if (is_integer) {
    return static_cast<float>(raw);
  }
  const float scale = width == 32
                          ? 4294967295.0f
                          : static_cast<float>((UINT32_C(1) << width) - 1);
  return static_cast<float>(raw) / scale;
}

}  // namespace

bool DecodeXenosVertexAttribute(const GlesVertexFetchFormat& format,
                                const uint8_t* source, float output[4],
                                std::string& diagnostic) {
  std::fill(output, output + 4, 0.0f);
  diagnostic.clear();
  if (!source) {
    diagnostic = "null Xenos vertex attribute data";
    return false;
  }
  bool decoded = false;
  switch (format.format) {
    case xenos::VertexFormat::k_8_8_8_8:
    case xenos::VertexFormat::k_2_10_10_10:
    case xenos::VertexFormat::k_10_11_11:
    case xenos::VertexFormat::k_11_11_10:
    case xenos::VertexFormat::k_16_16:
    case xenos::VertexFormat::k_16_16_16_16:
    case xenos::VertexFormat::k_16_16_FLOAT:
    case xenos::VertexFormat::k_16_16_16_16_FLOAT:
    case xenos::VertexFormat::k_32:
    case xenos::VertexFormat::k_32_32:
    case xenos::VertexFormat::k_32_32_32_32:
    case xenos::VertexFormat::k_32_FLOAT:
    case xenos::VertexFormat::k_32_32_FLOAT:
    case xenos::VertexFormat::k_32_32_32_FLOAT:
    case xenos::VertexFormat::k_32_32_32_32_FLOAT:
      break;
    default:
      diagnostic = "unsupported Xenos vertex format for CPU attribute decoding";
      return false;
  }
  const uint32_t component_count =
      static_cast<uint32_t>(xenos::GetVertexFormatComponentCount(format.format));
  const uint32_t used = format.used_components;
  const bool is_signed = format.is_signed;
  const bool is_integer = format.is_integer;
  const auto signed_mode = format.signed_rf_mode;

  auto decode_packed = [&](const uint32_t widths[4], const uint32_t offsets[4],
                           const uint32_t words[4]) {
    for (uint32_t c = 0; c < component_count; ++c) {
      if (!(used & (UINT32_C(1) << c))) {
        continue;
      }
      const uint32_t raw = (ReadU32(source + words[c] * 4) >> offsets[c]) &
                           ((UINT32_C(1) << widths[c]) - 1);
      output[c] = DecodeIntegerComponent(raw, widths[c], is_signed, is_integer, signed_mode);
    }
  };

  switch (format.format) {
    case xenos::VertexFormat::k_8_8_8_8: {
      const uint32_t widths[4] = {8, 8, 8, 8};
      const uint32_t offsets[4] = {0, 8, 16, 24};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      decoded = true;
      break;
    }
    case xenos::VertexFormat::k_2_10_10_10: {
      const uint32_t widths[4] = {10, 10, 10, 2};
      const uint32_t offsets[4] = {0, 10, 20, 30};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      decoded = true;
      break;
    }
    case xenos::VertexFormat::k_10_11_11: {
      const uint32_t widths[4] = {11, 11, 10, 0};
      const uint32_t offsets[4] = {0, 11, 22, 0};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      decoded = true;
      break;
    }
    case xenos::VertexFormat::k_11_11_10: {
      const uint32_t widths[4] = {10, 11, 11, 0};
      const uint32_t offsets[4] = {0, 10, 21, 0};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      decoded = true;
      break;
    }
    case xenos::VertexFormat::k_16_16:
    case xenos::VertexFormat::k_16_16_16_16: {
      const uint32_t widths[4] = {16, 16, 16, 16};
      const uint32_t offsets[4] = {0, 16, 0, 16};
      const uint32_t words[4] = {0, 0, 1, 1};
      for (uint32_t c = 0; c < component_count; ++c) {
        if (used & (UINT32_C(1) << c)) {
          const uint32_t raw = (ReadU32(source + words[c] * 4) >> offsets[c]) & 0xFFFFu;
          output[c] = DecodeIntegerComponent(raw, 16, is_signed, is_integer, signed_mode);
        }
      }
      decoded = true;
      break;
    }
    case xenos::VertexFormat::k_16_16_FLOAT:
    case xenos::VertexFormat::k_16_16_16_16_FLOAT: {
      if (is_integer) {
        diagnostic = "Xenos half-float format cannot be decoded as an integer attribute";
        return false;
      }
      for (uint32_t c = 0; c < component_count; ++c) {
        if (used & (UINT32_C(1) << c)) {
          const uint32_t word = c / 2;
          const uint32_t lane = c & 1;
          output[c] = HalfToFloat(ReadU16(source + word * 4 + lane * 2));
        }
      }
      decoded = true;
      break;
    }
    case xenos::VertexFormat::k_32:
    case xenos::VertexFormat::k_32_32:
    case xenos::VertexFormat::k_32_32_32_32: {
      for (uint32_t c = 0; c < component_count; ++c) {
        if (used & (UINT32_C(1) << c)) {
          const uint32_t raw = ReadU32(source + c * 4);
          output[c] = DecodeIntegerComponent(raw, 32, is_signed, is_integer, signed_mode);
        }
      }
      decoded = true;
      break;
    }
    case xenos::VertexFormat::k_32_FLOAT:
    case xenos::VertexFormat::k_32_32_FLOAT:
    case xenos::VertexFormat::k_32_32_32_FLOAT:
    case xenos::VertexFormat::k_32_32_32_32_FLOAT: {
      if (is_integer) {
        diagnostic = "Xenos float format cannot be decoded as an integer attribute";
        return false;
      }
      for (uint32_t c = 0; c < component_count; ++c) {
        if (used & (UINT32_C(1) << c)) {
          output[c] = std::bit_cast<float>(ReadU32(source + c * 4));
        }
      }
      decoded = true;
      break;
    }
    default:
      diagnostic = "unsupported Xenos vertex format for CPU attribute decoding";
      return false;
  }
  if (!decoded) {
    diagnostic = "Xenos vertex format did not produce a decoded attribute";
    return false;
  }
  if (format.exp_adjust) {
    const float scale = std::ldexp(1.0f, format.exp_adjust);
    if (!std::isfinite(scale) || scale == 0.0f) {
      diagnostic = "Xenos vertex exponent adjustment is outside finite float32 range";
      return false;
    }
    for (uint32_t component = 0; component < component_count; ++component) {
      if (used & (UINT32_C(1) << component)) {
        output[component] *= scale;
      }
    }
  }
  return true;
}

}  // namespace rex::graphics::gles
