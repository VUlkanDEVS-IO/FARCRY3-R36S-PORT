#pragma once

#include <cstddef>
#include <cstdint>

#include <GLES3/gl3.h>
#include <rex/graphics/primitive_processor.h>

namespace rex::graphics::gles {

// Resolves the index data produced by the shared Xenos PrimitiveProcessor.
// Implementations must distinguish all ProcessedIndexBufferType values:
// - kGuestDMA: bind the GLES buffer mirroring SharedMemory and return
//   guest_index_base as the byte offset.
// - kHostConverted: resolve host_index_buffer_handle to the per-frame converted
//   index allocation and return its byte offset.
// - kHostBuiltinForAuto / kHostBuiltinForDMA: resolve the built-in index buffer
//   and use GetBuiltinIndexBufferOffsetBytes(host_index_buffer_handle).
// kNone is never passed to Resolve.
class IndexBufferProvider {
 public:
  virtual ~IndexBufferProvider() = default;
  virtual bool Resolve(const PrimitiveProcessor::ProcessingResult& draw,
                       GLuint& buffer_out, std::uintptr_t& byte_offset_out) = 0;
};

class DrawBridge final {
 public:
  explicit DrawBridge(IndexBufferProvider& index_buffers)
      : index_buffers_(index_buffers) {}

  // Called by the GLES CommandProcessor::IssueDraw implementation after it has
  // bound the translated Xenos program, vertex input and render target.
  // The shared PrimitiveProcessor remains the sole authority for topology,
  // endian normalization, primitive restart and index conversion.
  // This bridge supports non-tessellated GLES 3.x draws only. Xenos tessellation
  // patches are rejected until a dedicated tessellation translation exists.
  bool IssueDraw(PrimitiveProcessor& primitive_processor);

  GLenum last_error() const { return last_error_; }

 private:
  static bool ToGlTopology(xenos::PrimitiveType primitive, GLenum& mode_out);
  IndexBufferProvider& index_buffers_;
  GLenum last_error_ = GL_NO_ERROR;
};

}  // namespace rex::graphics::gles
