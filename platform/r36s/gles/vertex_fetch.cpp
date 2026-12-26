#include "vertex_fetch.h"

#include <rex/graphics/shared_memory.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

namespace rex::graphics::gles {
namespace {

uint32_t GlScalarSize(GLenum type) {
  switch (type) {
    case GL_BYTE:
    case GL_UNSIGNED_BYTE: return 1;
    case GL_SHORT:
    case GL_UNSIGNED_SHORT:
    case GL_HALF_FLOAT: return 2;
    case GL_INT:
    case GL_UNSIGNED_INT:
    case GL_FLOAT:
    case GL_INT_2_10_10_10_REV:
    case GL_UNSIGNED_INT_2_10_10_10_REV: return 4;
    default: return 0;
  }
}

}  // namespace

GlesVertexFetch::~GlesVertexFetch() {
  Shutdown();
}

bool GlesVertexFetch::DescribeAttribute(
    const Shader::VertexBinding::Attribute& source,
    std::span<const GlesVertexAttributeLocation> locations,
    GlesVertexAttribute& output, std::string& diagnostic) {
  const auto& fetch = source.fetch_instr;
  if (fetch.attributes.offset < 0 || fetch.attributes.exp_adjust != 0) {
    diagnostic = "negative vertex attribute offset or exponent adjustment is unsupported";
    return false;
  }
  if (fetch.result.storage_target != InstructionStorageTarget::kRegister ||
      fetch.result.storage_index >= 64) {
    diagnostic = "vertex fetch result is not a valid Xenos temporary register";
    return false;
  }
  const auto location = std::find_if(locations.begin(), locations.end(),
                                     [&fetch](const auto& item) {
                                       return item.guest_register == fetch.result.storage_index;
                                     });
  if (location == locations.end() || location->gl_location >= 16) {
    diagnostic = "no valid GLES input location was assigned to this Xenos fetch result";
    return false;
  }
  if (fetch.attributes.data_format == xenos::VertexFormat::kUndefined) {
    diagnostic = "undefined Xenos vertex format";
    return false;
  }

  output.location = location->gl_location;
  output.offset_bytes = static_cast<uint32_t>(fetch.attributes.offset);
  output.normalized = fetch.attributes.is_integer ? GL_FALSE : GL_TRUE;
  output.integer = fetch.attributes.is_integer;

  const bool signed_data = fetch.attributes.is_signed;
  if (signed_data && fetch.attributes.signed_rf_mode !=
                         xenos::SignedRepeatingFractionMode::kZeroClampMinusOne) {
    diagnostic = "Xenos signed repeating-fraction mode is not directly representable by GLES attributes";
    return false;
  }
  switch (fetch.attributes.data_format) {
    case xenos::VertexFormat::k_8_8_8_8:
      output.components = 4;
      output.type = signed_data ? GL_BYTE : GL_UNSIGNED_BYTE;
      break;
    case xenos::VertexFormat::k_2_10_10_10:
      if (output.integer) {
        diagnostic = "packed 2_10_10_10 integer attributes require explicit unpacking";
        return false;
      }
      output.components = 4;
      output.type = signed_data ? GL_INT_2_10_10_10_REV
                                : GL_UNSIGNED_INT_2_10_10_10_REV;
      break;
    case xenos::VertexFormat::k_16_16:
      output.components = 2;
      output.type = signed_data ? GL_SHORT : GL_UNSIGNED_SHORT;
      break;
    case xenos::VertexFormat::k_16_16_16_16:
      output.components = 4;
      output.type = signed_data ? GL_SHORT : GL_UNSIGNED_SHORT;
      break;
    case xenos::VertexFormat::k_16_16_FLOAT:
      if (output.integer) {
        diagnostic = "floating-point Xenos format cannot feed an integer GLES attribute";
        return false;
      }
      output.components = 2;
      output.type = GL_HALF_FLOAT;
      output.normalized = GL_FALSE;
      output.integer = false;
      break;
    case xenos::VertexFormat::k_16_16_16_16_FLOAT:
      if (output.integer) {
        diagnostic = "floating-point Xenos format cannot feed an integer GLES attribute";
        return false;
      }
      output.components = 4;
      output.type = GL_HALF_FLOAT;
      output.normalized = GL_FALSE;
      output.integer = false;
      break;
    case xenos::VertexFormat::k_32:
      if (!output.integer) {
        diagnostic = "32-bit integer vertex formats require integer shader inputs";
        return false;
      }
      output.components = 1;
      output.type = signed_data ? GL_INT : GL_UNSIGNED_INT;
      break;
    case xenos::VertexFormat::k_32_32:
      if (!output.integer) {
        diagnostic = "32-bit integer vertex formats require integer shader inputs";
        return false;
      }
      output.components = 2;
      output.type = signed_data ? GL_INT : GL_UNSIGNED_INT;
      break;
    case xenos::VertexFormat::k_32_32_32_32:
      if (!output.integer) {
        diagnostic = "32-bit integer vertex formats require integer shader inputs";
        return false;
      }
      output.components = 4;
      output.type = signed_data ? GL_INT : GL_UNSIGNED_INT;
      break;
    case xenos::VertexFormat::k_32_FLOAT:
      if (output.integer) {
        diagnostic = "floating-point Xenos format cannot feed an integer GLES attribute";
        return false;
      }
      output.components = 1;
      output.type = GL_FLOAT;
      output.normalized = GL_FALSE;
      output.integer = false;
      break;
    case xenos::VertexFormat::k_32_32_FLOAT:
      if (output.integer) {
        diagnostic = "floating-point Xenos format cannot feed an integer GLES attribute";
        return false;
      }
      output.components = 2;
      output.type = GL_FLOAT;
      output.normalized = GL_FALSE;
      output.integer = false;
      break;
    case xenos::VertexFormat::k_32_32_32_FLOAT:
      if (output.integer) {
        diagnostic = "floating-point Xenos format cannot feed an integer GLES attribute";
        return false;
      }
      output.components = 3;
      output.type = GL_FLOAT;
      output.normalized = GL_FALSE;
      output.integer = false;
      break;
    case xenos::VertexFormat::k_32_32_32_32_FLOAT:
      if (output.integer) {
        diagnostic = "floating-point Xenos format cannot feed an integer GLES attribute";
        return false;
      }
      output.components = 4;
      output.type = GL_FLOAT;
      output.normalized = GL_FALSE;
      output.integer = false;
      break;
    default:
      diagnostic = "Xenos vertex format requires shader-side unpacking not implemented by GLES attributes";
      return false;
  }

  if (output.integer && output.normalized) {
    diagnostic = "integer vertex input cannot request normalized conversion";
    return false;
  }
  if (output.type == GL_INT_2_10_10_10_REV ||
      output.type == GL_UNSIGNED_INT_2_10_10_10_REV) {
    output.element_size_bytes = 4;
  } else {
    const uint32_t scalar_size = GlScalarSize(output.type);
    if (!scalar_size || output.components > UINT32_MAX / scalar_size) {
      diagnostic = "invalid GLES vertex attribute type/size";
      return false;
    }
    output.element_size_bytes = scalar_size * static_cast<uint32_t>(output.components);
  }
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

  const uint32_t stride_bytes = source.stride_words * sizeof(uint32_t);
  uint32_t max_attribute_end = 0;
  std::vector<GlesVertexAttribute> attributes;
  attributes.reserve(source.attributes.size());
  for (const auto& attribute : source.attributes) {
    GlesVertexAttribute layout;
    if (!DescribeAttribute(attribute, locations, layout, diagnostic)) {
      return false;
    }
    if (layout.offset_bytes > UINT32_MAX - layout.element_size_bytes) {
      diagnostic = "vertex attribute byte range overflow";
      return false;
    }
    max_attribute_end = std::max(max_attribute_end,
                                 layout.offset_bytes + layout.element_size_bytes);
    attributes.push_back(layout);
  }

  if (max_attribute_end > stride_bytes || max_attribute_end > UINT32_MAX - 3) {
    diagnostic = "vertex attribute extends beyond the binding stride";
    return false;
  }
  max_attribute_end = (max_attribute_end + 3u) & ~3u;

  const uint64_t fetch_size_bytes = uint64_t(fetch.size) * sizeof(uint32_t);
  uint64_t relative_offset = 0;
  size_t upload_size = 0;
  if (!CalculateUploadRange(min_vertex, vertex_count, stride_bytes, max_attribute_end,
                            fetch_size_bytes, relative_offset, upload_size) ||
      upload_size > static_cast<size_t>(std::numeric_limits<GLsizeiptr>::max())) {
    diagnostic = "requested vertex range exceeds the guest fetch-constant bounds";
    return false;
  }

  const uint64_t guest_base = uint64_t(fetch.address) * sizeof(uint32_t);
  const uint64_t guest_offset = guest_base + relative_offset;
  if (guest_offset > SharedMemory::kBufferSize ||
      upload_size > SharedMemory::kBufferSize - guest_offset) {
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

  if (min_vertex > static_cast<uint32_t>(std::numeric_limits<GLint>::max()) ||
      stride_bytes > static_cast<uint32_t>(std::numeric_limits<GLsizei>::max())) {
    diagnostic = "vertex base exceeds GLES GLint range";
    return false;
  }

  GLint previous_array_buffer = 0;
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous_array_buffer);
  GLuint buffer = 0;
  glGenBuffers(1, &buffer);
  if (!buffer) {
    diagnostic = "glGenBuffers failed for vertex stream";
    return false;
  }
  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(staging.size()),
               staging.data(), GL_STREAM_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous_array_buffer));
  const GLenum gl_error = glGetError();
  if (gl_error != GL_NO_ERROR) {
    glDeleteBuffers(1, &buffer);
    diagnostic = "GLES buffer upload failed with error " + std::to_string(gl_error);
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
  output.stride_bytes = stride_bytes;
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
    if (attribute.integer) {
      glVertexAttribIPointer(attribute.location, attribute.components, attribute.type,
                             static_cast<GLsizei>(binding.stride_bytes),
                             reinterpret_cast<const void*>(uintptr_t(attribute.offset_bytes)));
    } else {
      glVertexAttribPointer(attribute.location, attribute.components, attribute.type,
                            attribute.normalized, static_cast<GLsizei>(binding.stride_bytes),
                            reinterpret_cast<const void*>(uintptr_t(attribute.offset_bytes)));
    }
    glEnableVertexAttribArray(attribute.location);
  }
  glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous_array_buffer));
  const GLenum gl_error = glGetError();
  if (gl_error != GL_NO_ERROR) {
    diagnostic = "GLES vertex attribute binding failed with error " + std::to_string(gl_error);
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
