#include "vertex_fetch.h"

#include <rex/graphics/shared_memory.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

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

uint32_t FormatNeededBytes(const ParsedVertexFetchInstruction& fetch) {
  switch (fetch.attributes.data_format) {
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
      return 0;
  }
  const uint32_t needed_words =
      xenos::GetVertexFormatNeededWords(fetch.attributes.data_format,
                                        fetch.result.GetUsedResultComponents());
  if (!needed_words) {
    return 0;
  }
  return (std::bit_width(needed_words)) * sizeof(uint32_t);
}

bool DecodeAttribute(const ParsedVertexFetchInstruction& fetch, const uint8_t* source,
                     float output[4], std::string& diagnostic) {
  std::fill(output, output + 4, 0.0f);
  if (!source || fetch.attributes.exp_adjust != 0) {
    diagnostic = "null vertex data or non-zero Xenos exponent adjustment";
    return false;
  }

  const auto format = fetch.attributes.data_format;
  const uint32_t component_count = static_cast<uint32_t>(
      xenos::GetVertexFormatComponentCount(format));
  const uint32_t used = fetch.result.GetUsedResultComponents();
  const bool is_signed = fetch.attributes.is_signed;
  const bool is_integer = fetch.attributes.is_integer;
  const auto signed_mode = fetch.attributes.signed_rf_mode;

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

  switch (format) {
    case xenos::VertexFormat::k_8_8_8_8: {
      const uint32_t widths[4] = {8, 8, 8, 8};
      const uint32_t offsets[4] = {0, 8, 16, 24};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      return true;
    }
    case xenos::VertexFormat::k_2_10_10_10: {
      const uint32_t widths[4] = {10, 10, 10, 2};
      const uint32_t offsets[4] = {0, 10, 20, 30};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      return true;
    }
    case xenos::VertexFormat::k_10_11_11: {
      const uint32_t widths[4] = {11, 11, 10, 0};
      const uint32_t offsets[4] = {0, 11, 22, 0};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      return true;
    }
    case xenos::VertexFormat::k_11_11_10: {
      const uint32_t widths[4] = {10, 11, 11, 0};
      const uint32_t offsets[4] = {0, 10, 21, 0};
      const uint32_t words[4] = {0, 0, 0, 0};
      decode_packed(widths, offsets, words);
      return true;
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
      return true;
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
      return true;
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
      return true;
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
      return true;
    }
    default:
      diagnostic = "unsupported Xenos vertex format for CPU attribute decoding";
      return false;
  }
}

}  // namespace

GlesVertexFetch::~GlesVertexFetch() {
  Shutdown();
}

bool GlesVertexFetch::DescribeAttribute(
    const Shader::VertexBinding::Attribute& source,
    std::span<const GlesVertexAttributeLocation> locations,
    uint32_t output_attribute_index, GlesVertexAttribute& output,
    std::string& diagnostic) {
  const auto& fetch = source.fetch_instr;
  if (fetch.attributes.offset < 0 || fetch.attributes.exp_adjust != 0 ||
      fetch.attributes.is_index_rounded) {
    diagnostic = "negative vertex attribute offset, index rounding, or exponent adjustment is unsupported";
    return false;
  }
  if (fetch.result.storage_target != InstructionStorageTarget::kRegister ||
      fetch.result.storage_index >= 64 || fetch.dword_index == UINT32_MAX) {
    diagnostic = "vertex fetch result has invalid Xenos instruction metadata";
    return false;
  }
  const auto location = std::find_if(
      locations.begin(), locations.end(), [&fetch](const auto& item) {
        return item.guest_fetch_instruction_index == fetch.dword_index;
      });
  if (location == locations.end() || location->gl_location >= 16) {
    diagnostic = "no valid GLES input location was assigned to this Xenos fetch instruction";
    return false;
  }
  if (fetch.attributes.data_format == xenos::VertexFormat::kUndefined) {
    diagnostic = "undefined Xenos vertex format";
    return false;
  }
  const uint32_t source_size = FormatNeededBytes(fetch);
  if (!source_size || output_attribute_index > UINT32_MAX / (4 * sizeof(float))) {
    diagnostic = "Xenos vertex format has no active source words or output offset overflow";
    return false;
  }

  output.location = location->gl_location;
  output.components = 4;
  output.type = GL_FLOAT;
  output.normalized = GL_FALSE;
  output.integer = false;
  output.offset_bytes = output_attribute_index * 4 * sizeof(float);
  output.source_offset_bytes = static_cast<uint32_t>(fetch.attributes.offset) * sizeof(uint32_t);
  output.element_size_bytes = source_size;
  return true;
}

bool GlesVertexFetch::TransformEndian(uint8_t* data, size_t size, xenos::Endian endian) {
  if (endian == xenos::Endian::kNone) {
    return true;
  }
  if (!data || (size & 3)) {
    return false;
  }
  for (size_t i = 0; i < size; i += 4) {
    uint8_t* p = data + i;
    const uint8_t a = p[0], b = p[1], c = p[2], d = p[3];
    switch (endian) {
      case xenos::Endian::k8in16:
        p[0] = b; p[1] = a; p[2] = d; p[3] = c;
        break;
      case xenos::Endian::k8in32:
        p[0] = d; p[1] = c; p[2] = b; p[3] = a;
        break;
      case xenos::Endian::k16in32:
        p[0] = c; p[1] = d; p[2] = a; p[3] = b;
        break;
      default:
        return false;
    }
  }
  return true;
}

bool GlesVertexFetch::CalculateUploadRange(uint32_t min_vertex, uint32_t vertex_count,
                                           uint32_t stride_bytes, uint32_t max_attribute_end,
                                           uint64_t fetch_size_bytes, uint64_t& offset_out,
                                           size_t& size_out) {
  if (!vertex_count || !stride_bytes || !max_attribute_end ||
      max_attribute_end > stride_bytes) {
    return false;
  }
  const uint64_t first = uint64_t(min_vertex) * stride_bytes;
  const uint64_t last_vertex = uint64_t(min_vertex) + vertex_count - 1;
  if (last_vertex > UINT64_MAX / stride_bytes) {
    return false;
  }
  const uint64_t end = last_vertex * stride_bytes + max_attribute_end;
  if (end < first || end > fetch_size_bytes || end - first > SIZE_MAX) {
    return false;
  }
  offset_out = first;
  size_out = static_cast<size_t>(end - first);
  return size_out != 0;
}

bool GlesVertexFetch::Upload(
    const Shader::VertexBinding& source,
    std::span<const GlesVertexAttributeLocation> locations,
    uint32_t min_vertex, uint32_t vertex_count, GlesVertexBinding& output,
    std::string& diagnostic) {
  output = {};
  diagnostic.clear();
  if (!vertex_count || !source.stride_words ||
      source.stride_words > UINT32_MAX / sizeof(uint32_t) || source.attributes.empty()) {
    diagnostic = "empty or invalid upstream vertex binding";
    return false;
  }

  const xenos::xe_gpu_vertex_fetch_t fetch = registers_.GetVertexFetch(source.fetch_constant);
  if (fetch.type != xenos::FetchConstantType::kVertex) {
    diagnostic = "shader binding references a non-vertex fetch constant";
    return false;
  }

  const uint32_t source_stride_bytes = source.stride_words * sizeof(uint32_t);
  uint32_t max_attribute_end = 0;
  std::vector<GlesVertexAttribute> attributes;
  attributes.reserve(source.attributes.size());
  for (uint32_t i = 0; i < source.attributes.size(); ++i) {
    GlesVertexAttribute layout;
    if (!DescribeAttribute(source.attributes[i], locations, i, layout, diagnostic)) {
      return false;
    }
    if (layout.source_offset_bytes > UINT32_MAX - layout.element_size_bytes) {
      diagnostic = "vertex attribute byte range overflow";
      return false;
    }
    max_attribute_end = std::max(max_attribute_end,
                                 layout.source_offset_bytes + layout.element_size_bytes);
    attributes.push_back(layout);
  }

  if (max_attribute_end > source_stride_bytes || max_attribute_end > UINT32_MAX - 3) {
    diagnostic = "vertex attribute extends beyond the Xenos binding stride";
    return false;
  }
  max_attribute_end = (max_attribute_end + 3u) & ~3u;

  const uint64_t fetch_size_bytes = uint64_t(fetch.size) * sizeof(uint32_t);
  uint64_t relative_offset = 0;
  size_t upload_size = 0;
  if (!CalculateUploadRange(min_vertex, vertex_count, source_stride_bytes, max_attribute_end,
                            fetch_size_bytes, relative_offset, upload_size) ||
      upload_size > static_cast<size_t>(std::numeric_limits<GLsizeiptr>::max())) {
    diagnostic = "requested vertex range exceeds the guest fetch-constant bounds";
    return false;
  }

  const uint64_t guest_base = uint64_t(fetch.address) * sizeof(uint32_t);
  const uint64_t guest_offset = guest_base + relative_offset;
  if (guest_offset > SharedMemory::kBufferSize ||
      upload_size > SharedMemory::kBufferSize - guest_offset ||
      guest_offset > UINT32_MAX) {
    diagnostic = "requested vertex range exceeds guest physical shared memory";
    return false;
  }
  const void* guest_source =
      guest_memory_.TranslatePhysical<const void*>(static_cast<uint32_t>(guest_offset));
  if (!guest_source) {
    diagnostic = "guest memory translation returned null for vertex range";
    return false;
  }

  std::vector<uint8_t> staging;
  try {
    staging.resize(upload_size);
  } catch (...) {
    diagnostic = "CPU staging allocation failed for vertex stream";
    return false;
  }
  std::memcpy(staging.data(), guest_source, upload_size);
  if (!TransformEndian(staging.data(), staging.size(), fetch.endian)) {
    diagnostic = "unsupported Xenos vertex fetch endian mode or unaligned range";
    return false;
  }

  const uint64_t decoded_stride_64 = uint64_t(attributes.size()) * 4 * sizeof(float);
  const uint64_t decoded_size_64 = decoded_stride_64 * vertex_count;
  if (!decoded_stride_64 || decoded_stride_64 > UINT32_MAX ||
      decoded_size_64 > SIZE_MAX ||
      decoded_size_64 > static_cast<uint64_t>(std::numeric_limits<GLsizeiptr>::max())) {
    diagnostic = "decoded vertex attribute stream exceeds GLES buffer limits";
    return false;
  }
  const uint32_t decoded_stride = static_cast<uint32_t>(decoded_stride_64);
  std::vector<float> decoded;
  try {
    decoded.resize(static_cast<size_t>(decoded_size_64) / sizeof(float));
  } catch (...) {
    diagnostic = "CPU allocation failed for decoded float4 vertex attributes";
    return false;
  }

  for (uint32_t vertex = 0; vertex < vertex_count; ++vertex) {
    const uint8_t* source_vertex = staging.data() + size_t(vertex) * source_stride_bytes;
    for (size_t attribute_index = 0; attribute_index < source.attributes.size(); ++attribute_index) {
      const auto& layout = attributes[attribute_index];
      const auto& instruction = source.attributes[attribute_index].fetch_instr;
      const uint8_t* source_attribute = source_vertex + layout.source_offset_bytes;
      float values[4] = {};
      if (!DecodeAttribute(instruction, source_attribute, values, diagnostic)) {
        diagnostic = "Xenos fetch at microcode instruction " +
                     std::to_string(instruction.dword_index) + ": " + diagnostic;
        return false;
      }
      const size_t destination = size_t(vertex) * (decoded_stride / sizeof(float)) +
                                 attribute_index * 4;
      std::copy(values, values + 4, decoded.data() + destination);
    }
  }

  if (min_vertex > static_cast<uint32_t>(std::numeric_limits<GLint>::max()) ||
      decoded_stride > static_cast<uint32_t>(std::numeric_limits<GLsizei>::max())) {
    diagnostic = "vertex base exceeds GLES GLint/GLsizei range";
    return false;
  }

  GLint previous_array_buffer = 0;
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous_array_buffer);
  GLuint buffer = 0;
  glGenBuffers(1, &buffer);
  if (!buffer) {
    diagnostic = "glGenBuffers failed for decoded vertex stream";
    return false;
  }
  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(decoded_size_64),
               decoded.data(), GL_STREAM_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous_array_buffer));
  const GLenum gl_error = glGetError();
  if (gl_error != GL_NO_ERROR) {
    glDeleteBuffers(1, &buffer);
    diagnostic = "GLES decoded vertex upload failed with error " + std::to_string(gl_error);
    return false;
  }

  const uint32_t base_index = registers_.Get<reg::VGT_INDX_OFFSET>().indx_offset;
  const int64_t base_vertex = int64_t(base_index) - int64_t(min_vertex);
  if (base_vertex < std::numeric_limits<GLint>::min() ||
      base_vertex > std::numeric_limits<GLint>::max()) {
    glDeleteBuffers(1, &buffer);
    diagnostic = "GLES base-vertex adjustment exceeds GLint range";
    return false;
  }

  output.buffer = buffer;
  output.min_vertex = min_vertex;
  output.vertex_count = vertex_count;
  output.stride_bytes = decoded_stride;
  output.base_vertex = static_cast<GLint>(base_vertex);
  output.guest_vertex_index_bias = min_vertex;
  output.attributes = std::move(attributes);
  try {
    frame_buffers_.push_back(buffer);
  } catch (...) {
    glDeleteBuffers(1, &buffer);
    output = {};
    diagnostic = "per-frame vertex buffer tracking allocation failed";
    return false;
  }
  return true;
}

bool GlesVertexFetch::Bind(const GlesVertexBinding& binding, std::string& diagnostic) const {
  diagnostic.clear();
  if (!binding.buffer || !binding.stride_bytes || binding.attributes.empty()) {
    diagnostic = "invalid uploaded GLES vertex binding";
    return false;
  }
  GLint previous_array_buffer = 0;
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous_array_buffer);
  glBindBuffer(GL_ARRAY_BUFFER, binding.buffer);
  for (const auto& attribute : binding.attributes) {
    glVertexAttribPointer(attribute.location, 4, GL_FLOAT, GL_FALSE,
                          static_cast<GLsizei>(binding.stride_bytes),
                          reinterpret_cast<const void*>(uintptr_t(attribute.offset_bytes)));
    glEnableVertexAttribArray(attribute.location);
  }
  glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous_array_buffer));
  const GLenum gl_error = glGetError();
  if (gl_error != GL_NO_ERROR) {
    diagnostic = "GLES decoded vertex attribute binding failed with error " +
                 std::to_string(gl_error);
    return false;
  }
  return true;
}

void GlesVertexFetch::EndFrame() {
  if (!frame_buffers_.empty()) {
    glDeleteBuffers(static_cast<GLsizei>(frame_buffers_.size()), frame_buffers_.data());
    frame_buffers_.clear();
  }
}

void GlesVertexFetch::Shutdown() {
  EndFrame();
}

}  // namespace rex::graphics::gles
