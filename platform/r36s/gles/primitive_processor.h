#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include <GLES3/gl3.h>
#include <rex/graphics/primitive_processor.h>

#include "draw_bridge.h"

namespace rex::graphics::gles {

// GLES index-storage adapter for the upstream Xenos PrimitiveProcessor.
// Guest-DMA indices are streamed from the CPU-visible guest memory into a
// reusable GLES element buffer; converted and built-in indices use dedicated
// GL buffers. No 512 MiB GPU mirror is allocated.
class GlesPrimitiveProcessor final : public PrimitiveProcessor, public IndexBufferProvider {
 public:
  GlesPrimitiveProcessor(const RegisterFile& register_file, memory::Memory& memory,
                         SharedMemory& shared_memory);
  ~GlesPrimitiveProcessor() override;

  bool Initialize();
  void Shutdown(bool from_destructor = false);

  // Call after all draws for the frame have been submitted and completed.
  // Converted index buffers are draw-scoped CPU staging allocations uploaded
  // lazily on first Resolve and deleted here.
  void EndFrame();

  bool Resolve(const ProcessingResult& draw, GLuint& buffer_out,
               std::uintptr_t& byte_offset_out) override;

  // Must run before Resolve releases converted-index CPU staging.
  bool GetVertexIndexRange(const ProcessingResult& draw, uint32_t& min_index_out,
                           uint32_t& max_index_out) const;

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

  const RegisterFile& registers_;\n  memory::Memory& guest_memory_;
  GLuint guest_dma_index_buffer_ = 0;
  GLuint builtin_index_buffer_ = 0;
  size_t builtin_index_buffer_size_ = 0;
  std::vector<uint8_t> builtin_index_staging_;
  std::vector<ConvertedIndexBuffer> converted_buffers_;
  bool initialized_ = false;
};

}  // namespace rex::graphics::gles
