#include "vertex_fetch_decode.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>

using rex::graphics::gles::DecodeXenosVertexAttribute;
using rex::graphics::gles::GlesVertexFetchFormat;
using rex::graphics::xenos::SignedRepeatingFractionMode;
using rex::graphics::xenos::VertexFormat;

namespace {

bool Near(float actual, float expected, float epsilon = 0.00002f) {
  return std::fabs(actual - expected) <= epsilon;
}

bool Check(const char* name, const GlesVertexFetchFormat& format,
           const uint8_t* bytes, const float expected[4]) {
  float decoded[4] = {};
  std::string diagnostic;
  if (!DecodeXenosVertexAttribute(format, bytes, decoded, diagnostic)) {
    std::cerr << name << ": " << diagnostic << "\n";
    return false;
  }
  for (size_t i = 0; i < 4; ++i) {
    if (!Near(decoded[i], expected[i])) {
      std::cerr << name << ": component " << i << " expected " << expected[i]
                << ", got " << decoded[i] << "\n";
      return false;
    }
  }
  return true;
}

}  // namespace

int main() {
  const auto zero_clamp = SignedRepeatingFractionMode::kZeroClampMinusOne;

  const uint8_t rgba8[] = {0xFF, 0x80, 0x00, 0x40};
  const GlesVertexFetchFormat unorm8{VertexFormat::k_8_8_8_8, 0xF, false, false,
                                      zero_clamp, 0};
  const float expected_unorm8[] = {1.0f, 128.0f / 255.0f, 0.0f, 64.0f / 255.0f};
  if (!Check("8_8_8_8 UNORM", unorm8, rgba8, expected_unorm8)) return 1;

  const uint32_t packed_2101010 =
      UINT32_C(1023) | (UINT32_C(512) << 10) | (UINT32_C(3) << 30);
  const uint8_t packed_bytes[] = {
      static_cast<uint8_t>(packed_2101010),
      static_cast<uint8_t>(packed_2101010 >> 8),
      static_cast<uint8_t>(packed_2101010 >> 16),
      static_cast<uint8_t>(packed_2101010 >> 24)};
  const GlesVertexFetchFormat unorm2101010{VertexFormat::k_2_10_10_10, 0xF, false,
                                            false, zero_clamp, 0};
  const float expected_2101010[] = {1.0f, 512.0f / 1023.0f, 0.0f, 1.0f};
  if (!Check("2_10_10_10 UNORM", unorm2101010, packed_bytes, expected_2101010)) return 1;

  GlesVertexFetchFormat packed_exponent = unorm2101010;
  packed_exponent.exp_adjust = 1;
  const float expected_packed_exponent[] = {2.0f, (512.0f / 1023.0f) * 2.0f,
                                              0.0f, 2.0f};
  if (!Check("2_10_10_10 exp_adjust +1", packed_exponent, packed_bytes,
             expected_packed_exponent)) return 1;

  const uint32_t packed_101111 =
      UINT32_C(2047) | (UINT32_C(1024) << 11) | (UINT32_C(1023) << 22);
  const uint8_t packed_101111_bytes[] = {
      static_cast<uint8_t>(packed_101111),
      static_cast<uint8_t>(packed_101111 >> 8),
      static_cast<uint8_t>(packed_101111 >> 16),
      static_cast<uint8_t>(packed_101111 >> 24)};
  const GlesVertexFetchFormat unorm101111{VertexFormat::k_10_11_11, 0x7, false, false,
                                           zero_clamp, 0};
  const float expected_101111[] = {1.0f, 1024.0f / 2047.0f, 1.0f, 0.0f};
  if (!Check("10_11_11 UNORM", unorm101111, packed_101111_bytes, expected_101111)) return 1;

  const uint32_t packed_111110 =
      UINT32_C(1023) | (UINT32_C(1024) << 10) | (UINT32_C(2047) << 21);
  const uint8_t packed_111110_bytes[] = {
      static_cast<uint8_t>(packed_111110),
      static_cast<uint8_t>(packed_111110 >> 8),
      static_cast<uint8_t>(packed_111110 >> 16),
      static_cast<uint8_t>(packed_111110 >> 24)};
  const GlesVertexFetchFormat unorm111110{VertexFormat::k_11_11_10, 0x7, false, false,
                                           zero_clamp, 0};
  const float expected_111110[] = {1.0f, 1024.0f / 2047.0f, 1.0f, 0.0f};
  if (!Check("11_11_10 UNORM", unorm111110, packed_111110_bytes, expected_111110)) return 1;

  const uint32_t packed_1616 = UINT32_C(0x80007FFF);
  const uint8_t signed16_bytes[] = {
      static_cast<uint8_t>(packed_1616),
      static_cast<uint8_t>(packed_1616 >> 8),
      static_cast<uint8_t>(packed_1616 >> 16),
      static_cast<uint8_t>(packed_1616 >> 24)};
  const GlesVertexFetchFormat snorm16{VertexFormat::k_16_16, 0x3, true, false,
                                      zero_clamp, 0};
  const float expected_snorm16[] = {1.0f, -1.0f, 0.0f, 0.0f};
  if (!Check("16_16 SNORM", snorm16, signed16_bytes, expected_snorm16)) return 1;

  const uint32_t packed_half = UINT32_C(0xC0003C00);
  const uint8_t half_bytes[] = {
      static_cast<uint8_t>(packed_half),
      static_cast<uint8_t>(packed_half >> 8),
      static_cast<uint8_t>(packed_half >> 16),
      static_cast<uint8_t>(packed_half >> 24)};
  const GlesVertexFetchFormat half2{VertexFormat::k_16_16_FLOAT, 0x3, false, false,
                                     zero_clamp, 0};
  const float expected_half2[] = {1.0f, -2.0f, 0.0f, 0.0f};
  if (!Check("16_16_FLOAT", half2, half_bytes, expected_half2)) return 1;

  const uint32_t half4_word0 = UINT32_C(0xC0003C00);
  const uint32_t half4_word1 = UINT32_C(0xB8003800);
  const uint8_t half4_bytes[] = {
      static_cast<uint8_t>(half4_word0), static_cast<uint8_t>(half4_word0 >> 8),
      static_cast<uint8_t>(half4_word0 >> 16), static_cast<uint8_t>(half4_word0 >> 24),
      static_cast<uint8_t>(half4_word1), static_cast<uint8_t>(half4_word1 >> 8),
      static_cast<uint8_t>(half4_word1 >> 16), static_cast<uint8_t>(half4_word1 >> 24)};
  const GlesVertexFetchFormat half4{VertexFormat::k_16_16_16_16_FLOAT, 0xF, false,
                                     false, zero_clamp, 0};
  const float expected_half4[] = {1.0f, -2.0f, 0.5f, -0.5f};
  if (!Check("16_16_16_16_FLOAT", half4, half4_bytes, expected_half4)) return 1;

  const uint32_t float_bits = std::bit_cast<uint32_t>(1.25f);
  const uint8_t float_bytes[] = {
      static_cast<uint8_t>(float_bits),
      static_cast<uint8_t>(float_bits >> 8),
      static_cast<uint8_t>(float_bits >> 16),
      static_cast<uint8_t>(float_bits >> 24)};
  const GlesVertexFetchFormat float1{VertexFormat::k_32_FLOAT, 0x1, false, false,
                                      zero_clamp, 0};
  const float expected_float1[] = {1.25f, 0.0f, 0.0f, 0.0f};
  if (!Check("32_FLOAT", float1, float_bytes, expected_float1)) return 1;

  const uint32_t float3_bits[] = {
      std::bit_cast<uint32_t>(1.0f), std::bit_cast<uint32_t>(-1.0f),
      std::bit_cast<uint32_t>(2.5f)};
  const uint8_t float3_bytes[] = {
      static_cast<uint8_t>(float3_bits[0]), static_cast<uint8_t>(float3_bits[0] >> 8),
      static_cast<uint8_t>(float3_bits[0] >> 16), static_cast<uint8_t>(float3_bits[0] >> 24),
      static_cast<uint8_t>(float3_bits[1]), static_cast<uint8_t>(float3_bits[1] >> 8),
      static_cast<uint8_t>(float3_bits[1] >> 16), static_cast<uint8_t>(float3_bits[1] >> 24),
      static_cast<uint8_t>(float3_bits[2]), static_cast<uint8_t>(float3_bits[2] >> 8),
      static_cast<uint8_t>(float3_bits[2] >> 16), static_cast<uint8_t>(float3_bits[2] >> 24)};
  const GlesVertexFetchFormat float3{VertexFormat::k_32_32_32_FLOAT, 0x7, false,
                                      false, zero_clamp, 0};
  const float expected_float3[] = {1.0f, -1.0f, 2.5f, 0.0f};
  if (!Check("32_32_32_FLOAT", float3, float3_bytes, expected_float3)) return 1;

  const uint32_t signed_min = UINT32_C(0x80000000);
  const uint8_t signed32_bytes[] = {
      static_cast<uint8_t>(signed_min),
      static_cast<uint8_t>(signed_min >> 8),
      static_cast<uint8_t>(signed_min >> 16),
      static_cast<uint8_t>(signed_min >> 24)};
  const GlesVertexFetchFormat snorm32{VertexFormat::k_32, 0x1, true, false,
                                       zero_clamp, 0};
  const float expected_snorm32[] = {-1.0f, 0.0f, 0.0f, 0.0f};
  if (!Check("32 SNORM minimum", snorm32, signed32_bytes, expected_snorm32)) return 1;

  const uint32_t integer42 = 42;
  const uint8_t integer_bytes[] = {42, 0, 0, 0};
  const GlesVertexFetchFormat uint32_format{VertexFormat::k_32, 0x1, false, true,
                                            zero_clamp, 0};
  const float expected_uint32[] = {42.0f, 0.0f, 0.0f, 0.0f};
  (void)integer42;
  if (!Check("32 UINT", uint32_format, integer_bytes, expected_uint32)) return 1;

  GlesVertexFetchFormat exponent_adjusted = float1;
  exponent_adjusted.exp_adjust = 1;
  const float expected_exponent_adjusted[] = {2.5f, 0.0f, 0.0f, 0.0f};
  if (!Check("32_FLOAT exp_adjust +1", exponent_adjusted, float_bytes,
             expected_exponent_adjusted)) return 1;

  float decoded[4] = {};
  std::string diagnostic;
  GlesVertexFetchFormat invalid = float1;
  invalid.format = VertexFormat::kUndefined;
  if (DecodeXenosVertexAttribute(invalid, float_bytes, decoded, diagnostic)) {
    std::cerr << "undefined Xenos format unexpectedly accepted\\n";
    return 1;
  }

  std::cout << "Xenos CPU vertex attribute decode cases passed\n";
  return 0;
}
