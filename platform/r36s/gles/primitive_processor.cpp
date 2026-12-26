#include "primitive_processor.h"

#include <cstring>
#include <limits>
#include <utility>

namespace rex::graphics::gles {

GlesPrimitiveProcessor::GlesPrimitiveProcessor(const RegisterFile& register_file,
                                               memory::Memory& memory,
                                               SharedMemory& shared_memory)
    : PrimitiveProcessor(register_file, memory, shared_memory),
      registers_(register_file), guest_memory_(memory) {}

GlesPrimitiveProcessor::~GlesPrimitiveProcessor() {
  Shutdown(true);
}

bool GlesPrimitiveProcessor::Initialize() {
  if (initialized_) {
    return false;
  }

  // GLES 3 supports 32-bit element indices, triangle fans and line loops.
  // Quad lists are normalized to triangle lists. Point/rectangle expansion
  // remains an explicit shader variant and is rejected by DrawBridge until
  // that shader path is implemented.
  if (!InitializeCommon(true, true, true, false, false, false)) {
    Shutdown();
    return false;
  }

  initialized_ = true;
  return true;
}

void GlesPrimitiveProcessor::Shutdown(bool from_destructor) {
  DestroyConvertedBuffers();
  if (builtin_index_buffer_) {
    glDeleteBuffers(1, &builtin_index_buffer_);
    builtin_index_buffer_ = 0;
  }
  builtin_index_buffer_size_ = 0;
  builtin_index_staging_.clear();
  builtin_index_staging_.shrink_to_fit();
  if (guest_dma_index_buffer_) {
    glDeleteBuffers(1, &guest_dma_index_buffer_);
    guest_dma_index_buffer_ = 0;
  }
  initialized_ = false;

  if (!from_destructor) {
    ShutdownCommon();
  }
}

void GlesPrimitiveProcessor::EndFrame() {
  DestroyConvertedBuffers();
  ClearPerFrameCache();
}

bool GlesPrimitiveProcessor::UploadStagingBuffer(const void* data, size_t size_bytes,
                                                 GLenum usage, GLuint& buffer_out) {
  if (!data || !size_bytes ||
      size_bytes > static_cast<size_t>(std::numeric_limits<GLsizeiptr>::max())) {
    return false;
  }

  GLint previous_copy_write_buffer = 0;
  glGetIntegerv(GL_COPY_WRITE_BUFFER_BINDING, &previous_copy_write_buffer);

  GLuint buffer = buffer_out;
  const bool created = buffer == 0;
  if (created) {
    glGenBuffers(1, &buffer);
    if (!buffer) {
      return false;
    }
  }

  glBindBuffer(GL_COPY_WRITE_BUFFER, buffer);
  glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(size_bytes), data, usage);
  glBindBuffer(GL_COPY_WRITE_BUFFER, static_cast<GLuint>(previous_copy_write_buffer));

  const GLenum error = glGetError();
  if (error != GL_NO_ERROR) {
    if (created) {
      glDeleteBuffers(1, &buffer);
    }
    return false;
  }

  buffer_out = buffer;
  return true;
}

bool GlesPrimitiveProcessor::InitializeBuiltinIndexBuffer(
    size_t size_bytes, std::function<void(void*)> fill_callback) {
  if (!size_bytes || !fill_callback || builtin_index_buffer_) {
    return false;
  }

  std::vector<uint8_t> staging;
  try {
    staging.resize(size_bytes);
  } catch (...) {
    return false;
  }
  fill_callback(staging.data());

  if (!UploadStagingBuffer(staging.data(), staging.size(), GL_STATIC_DRAW,
                           builtin_index_buffer_)) {
    return false;
  }
  builtin_index_buffer_size_ = size_bytes;
  builtin_index_staging_ = std::move(staging);
  return true;
}

void* GlesPrimitiveProcessor::RequestHostConvertedIndexBufferForCurrentFrame(
    xenos::IndexFormat format, uint32_t index_count, bool coalign_for_simd,
    uint32_t coalignment_original_address, size_t& backend_handle_out) {
  const size_t index_size =
      format == xenos::IndexFormat::kInt16 ? sizeof(uint16_t) : sizeof(uint32_t);
  if (index_count > (std::numeric_limits<size_t>::max() / index_size)) {
    return nullptr;
  }

  const size_t data_size = index_size * static_cast<size_t>(index_count);
  const size_t padding = coalign_for_simd ? XE_GPU_PRIMITIVE_PROCESSOR_SIMD_SIZE : 0;
  if (data_size > std::numeric_limits<size_t>::max() - padding) {
    return nullptr;
  }

  ConvertedIndexBuffer converted;
  try {
    converted.staging.resize(data_size + padding);
  } catch (...) {
    return nullptr;
  }
  converted.data_size = data_size;
  if (coalign_for_simd) {
    const ptrdiff_t offset =
        GetSimdCoalignmentOffset(converted.staging.data(), coalignment_original_address);
    if (offset < 0 || static_cast<size_t>(offset) > padding) {
      return nullptr;
    }
    converted.data_offset = static_cast<size_t>(offset);
  }

  backend_handle_out = converted_buffers_.size();
  converted_buffers_.emplace_back(std::move(converted));
  ConvertedIndexBuffer& stored = converted_buffers_.back();
  return stored.staging.data() + stored.data_offset;
}


bool GlesPrimitiveProcessor::GetVertexIndexRange(const ProcessingResult& draw,
                                                 uint32_t& min_index_out,
                                                 uint32_t& max_index_out) const {
  min_index_out = 0;
  max_index_out = 0;
  if (!draw.host_draw_vertex_count) {
    return false;
  }

  const uint32_t base_index = registers_.Get<reg::VGT_INDX_OFFSET>().indx_offset;
  if (draw.index_buffer_type == ProcessedIndexBufferType::kNone) {
    const uint64_t last = uint64_t(base_index) + draw.host_draw_vertex_count - 1;
    if (last > xenos::kVertexIndexMask) {
      return false;
    }
    min_index_out = base_index;
    max_index_out = static_cast<uint32_t>(last);
    return true;
  }

  const size_t index_size =
      draw.host_index_format == xenos::IndexFormat::kInt16 ? sizeof(uint16_t) :
      draw.host_index_format == xenos::IndexFormat::kInt32 ? sizeof(uint32_t) : 0;
  if (!index_size || draw.host_draw_vertex_count > SIZE_MAX / index_size) {
    return false;
  }
  const size_t byte_count = index_size * static_cast<size_t>(draw.host_draw_vertex_count);
  const uint8_t* bytes = nullptr;

  switch (draw.index_buffer_type) {
    case ProcessedIndexBufferType::kGuestDMA: {
      if (draw.host_shader_index_endian != xenos::Endian::kNone ||
          draw.host_draw_vertex_count != draw.guest_draw_vertex_count ||
          draw.guest_index_base > SharedMemory::kBufferSize ||
          byte_count > SharedMemory::kBufferSize - draw.guest_index_base) {
        return false;
      }
      bytes = static_cast<const uint8_t*>(
          guest_memory_.TranslatePhysical<const void*>(draw.guest_index_base));
      break;
    }
    case ProcessedIndexBufferType::kHostConverted: {
      if (draw.host_index_buffer_handle >= converted_buffers_.size()) {
        return false;
      }
      const ConvertedIndexBuffer& converted = converted_buffers_[draw.host_index_buffer_handle];
      if (converted.staging.empty() || byte_count > converted.data_size ||
          converted.data_offset > converted.staging.size() ||
          byte_count > converted.staging.size() - converted.data_offset) {
        return false;
      }
      bytes = converted.staging.data() + converted.data_offset;
      break;
    }
    case ProcessedIndexBufferType::kHostBuiltinForAuto:
    case ProcessedIndexBufferType::kHostBuiltinForDMA: {
      const size_t offset = GetBuiltinIndexBufferOffsetBytes(draw.host_index_buffer_handle);
      if (offset > builtin_index_staging_.size() ||
          byte_count > builtin_index_staging_.size() - offset) {
        return false;
      }
      // DMA adapter buffers are not necessarily guest vertex IDs. The initial
      // GLES attribute path only accepts the auto-index adapter here.
      if (draw.index_buffer_type == ProcessedIndexBufferType::kHostBuiltinForDMA) {
        return false;
      }
      bytes = builtin_index_staging_.data() + offset;
      break;
    }
    case ProcessedIndexBufferType::kNone:
      return false;
  }

  if (!bytes) {
    return false;
  }

  uint32_t minimum = UINT32_MAX;
  uint32_t maximum = 0;
  bool found = false;
  for (uint32_t i = 0; i < draw.host_draw_vertex_count; ++i) {
    uint32_t index = 0;
    if (index_size == sizeof(uint16_t)) {
      uint16_t value = 0;
      std::memcpy(&value, bytes + size_t(i) * index_size, sizeof(value));
      index = value;
    } else {
      std::memcpy(&index, bytes + size_t(i) * index_size, sizeof(index));
    }

    if (draw.host_primitive_reset_enabled &&
        index == (index_size == sizeof(uint16_t) ? UINT16_MAX : UINT32_MAX)) {
      continue;
    }
    index &= xenos::kVertexIndexMask;
    const uint64_t effective_index = uint64_t(index) + base_index;
    if (effective_index > xenos::kVertexIndexMask) {
      return false;
    }
    minimum = std::min(minimum, static_cast<uint32_t>(effective_index));
    maximum = std::max(maximum, static_cast<uint32_t>(effective_index));
    found = true;
  }

  if (!found) {
    return false;
  }
  min_index_out = minimum;
  max_index_out = maximum;
  return true;
}

bool GlesPrimitiveProcessor::Resolve(const ProcessingResult& draw, GLuint& buffer_out,
                                     std::uintptr_t& byte_offset_out) {
  buffer_out = 0;
  byte_offset_out = 0;

  const size_t index_size =
      draw.host_index_format == xenos::IndexFormat::kInt16 ? sizeof(uint16_t) : sizeof(uint32_t);
  const size_t draw_bytes =
      index_size * static_cast<size_t>(draw.host_draw_vertex_count);

  switch (draw.index_buffer_type) {
    case ProcessedIndexBufferType::kNone:
      return false;

    case ProcessedIndexBufferType::kGuestDMA: {
      // GLES element fetch reads host-endian indices directly. Until the GLES
      // vertex shader path implements Xenos index endian conversion, only
      // accept DMA ranges already normalized to host byte order.
      if (draw.host_shader_index_endian != xenos::Endian::kNone) {
        return false;
      }
      const size_t guest_bytes =
          index_size * static_cast<size_t>(draw.guest_draw_vertex_count);
      if (draw.host_draw_vertex_count != draw.guest_draw_vertex_count ||
          draw.guest_index_base > SharedMemory::kBufferSize ||
          guest_bytes > SharedMemory::kBufferSize - draw.guest_index_base) {
        return false;
      }
      const void* guest_indices = guest_memory_.TranslatePhysical<const void*>(draw.guest_index_base);
      if (!guest_indices) {
        return false;
      }
      if (draw.host_index_format == xenos::IndexFormat::kInt32) {
        // Xenos consumes only the low 24 bits of a vertex index. Native GLES
        // element fetch consumes all 32 bits, so mask explicitly while
        // preserving the fixed restart sentinel produced by PrimitiveProcessor.
        std::vector<uint32_t> normalized_indices;
        try {
          normalized_indices.resize(draw.host_draw_vertex_count);
        } catch (...) {
          return false;
        }
        const auto* source = static_cast<const uint8_t*>(guest_indices);
        for (uint32_t i = 0; i < draw.host_draw_vertex_count; ++i) {
          uint32_t value = 0;
          std::memcpy(&value, source + size_t(i) * sizeof(value), sizeof(value));
          if (!(draw.host_primitive_reset_enabled && value == UINT32_MAX)) {
            value &= xenos::kVertexIndexMask;
          }
          normalized_indices[i] = value;
        }
        if (!UploadStagingBuffer(normalized_indices.data(), guest_bytes, GL_STREAM_DRAW,
                                 guest_dma_index_buffer_)) {
          return false;
        }
      } else if (!UploadStagingBuffer(guest_indices, guest_bytes, GL_STREAM_DRAW,
                                      guest_dma_index_buffer_)) {
        return false;
      }
      buffer_out = guest_dma_index_buffer_;
      byte_offset_out = 0;
      return true;
    }

    case ProcessedIndexBufferType::kHostConverted: {
      if (draw.host_index_buffer_handle >= converted_buffers_.size()) {
        return false;
      }
      ConvertedIndexBuffer& converted = converted_buffers_[draw.host_index_buffer_handle];
      if (!converted.data_size || draw_bytes > converted.data_size) {
        return false;
      }
      if (!converted.gl_buffer) {
        const void* data = converted.staging.data() + converted.data_offset;
        if (draw.host_index_format == xenos::IndexFormat::kInt32) {
          std::vector<uint32_t> normalized_indices;
          try {
            normalized_indices.resize(draw.host_draw_vertex_count);
          } catch (...) {
            return false;
          }
          const auto* source = static_cast<const uint8_t*>(data);
          for (uint32_t i = 0; i < draw.host_draw_vertex_count; ++i) {
            uint32_t value = 0;
            std::memcpy(&value, source + size_t(i) * sizeof(value), sizeof(value));
            if (!(draw.host_primitive_reset_enabled && value == UINT32_MAX)) {
              value &= xenos::kVertexIndexMask;
            }
            normalized_indices[i] = value;
          }
          if (!UploadStagingBuffer(normalized_indices.data(), draw_bytes, GL_STREAM_DRAW,
                                   converted.gl_buffer)) {
            return false;
          }
        } else if (!UploadStagingBuffer(data, converted.data_size, GL_STREAM_DRAW,
                                        converted.gl_buffer)) {
          return false;
        }
        // The GL buffer now owns the draw data. Release the CPU staging copy
        // immediately; the GPU allocation remains valid until EndFrame.
        std::vector<uint8_t>().swap(converted.staging);
      }
      buffer_out = converted.gl_buffer;
      byte_offset_out = 0;
      return true;
    }

    case ProcessedIndexBufferType::kHostBuiltinForAuto:
    case ProcessedIndexBufferType::kHostBuiltinForDMA: {
      const size_t offset = GetBuiltinIndexBufferOffsetBytes(draw.host_index_buffer_handle);
      if (!builtin_index_buffer_ || offset > builtin_index_buffer_size_ ||
          draw_bytes > builtin_index_buffer_size_ - offset) {
        return false;
      }
      buffer_out = builtin_index_buffer_;
      byte_offset_out = offset;
      return true;
    }
  }

  return false;
}

void GlesPrimitiveProcessor::DestroyConvertedBuffers() {
  for (ConvertedIndexBuffer& converted : converted_buffers_) {
    if (converted.gl_buffer) {
      glDeleteBuffers(1, &converted.gl_buffer);
      converted.gl_buffer = 0;
    }
  }
  converted_buffers_.clear();
}

}  // namespace rex::graphics::gles
