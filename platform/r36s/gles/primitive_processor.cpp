#include "primitive_processor.h"

#include <limits>
#include <utility>

namespace rex::graphics::gles {

GlesPrimitiveProcessor::GlesPrimitiveProcessor(const RegisterFile& register_file,
                                               memory::Memory& memory,
                                               SharedMemory& shared_memory)
    : PrimitiveProcessor(register_file, memory, shared_memory), guest_memory_(memory) {}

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
      if (!UploadStagingBuffer(guest_indices, guest_bytes, GL_STREAM_DRAW,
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
        if (!UploadStagingBuffer(data, converted.data_size, GL_STREAM_DRAW,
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
