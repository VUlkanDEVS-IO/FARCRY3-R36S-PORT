#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include <GLES3/gl3.h>
#include <rex/graphics/primitive_processor.h>

#include "draw_bridge.h"

namespace rex::graphics::gles {

// GLES storage adapter for the upstream Xenos PrimitiveProcessor. The caller
// supplies the GL buffer backing the GLES shared-memory mirror (512 MiB guest
// physical address space). The mirror itself is owned by the SharedMemory
// implementation and must be synchronized before Process/Resolve.
class GlesPrimitiveProcessor final : public PrimitiveProcessor, public IndexBufferProvider {
 public:
  GlesPrimitiveProcessor(const RegisterFile& register_file, memory::Memory& memory,
                         SharedMemory& shared_memory, GLuint shared_memory_buffer);
  ~GlesPrimitiveProcessor() override;

  bool Initialize();
  void Shutdown(bool from_destructor = false);

  // Call after all draws for the frame have been submitted and completed.
  // Converted index buffers are draw-scoped CPU staging allocations uploaded
  // lazily on first Resolve and deleted here.
  void EndFrame();

  bool Resolve(const ProcessingResult& draw, GLuint& buffer_out,
               std::uintptr_t& byte_offset_out) override;

 protected:
  bool InitializeBuiltinIndexBuffer(size_t size_bytes,
                                    std::function<void(void*)> fill_callback) override;
  void* RequestHostConvertedIndexBufferForCurrentFrame(
      xenos::IndexFormat format, uint32_t index_count, bool coalign_for_simd,
      uint32_t coalignment_original_address, size_t& backend_handle_out) override;

 private:
  struct ConvertedIndexBuffer {
    std::vector<uint8_t> staging;
    size_t data_offset = 0;
    size_t data_size = 0;
    GLuint gl_buffer = 0;
  };

  bool UploadStagingBuffer(const void* data, size_t size_bytes, GLenum usage, GLuint& buffer_out);
  void DestroyConvertedBuffers();

  GLuint shared_memory_buffer_ = 0;
  GLuint builtin_index_buffer_ = 0;
  size_t builtin_index_buffer_size_ = 0;
  std::vector<ConvertedIndexBuffer> converted_buffers_;
  bool initialized_ = false;
};

}  // namespace rex::graphics::gles
