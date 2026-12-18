#pragma once

#include <cstddef>
#include <cstdint>

#include <GLES3/gl3.h>
#include <rex/graphics/primitive_processor.h>

namespace rex::graphics::gles {

// Supplies the GL element buffer corresponding to the already-normalized
// PrimitiveProcessor result. Implementations own guest DMA uploads and the
// per-frame converted/builtin index buffers.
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
  bool IssueDraw(PrimitiveProcessor& primitive_processor);

  GLenum last_error() const { return last_error_; }

 private:
  static bool ToGlTopology(xenos::PrimitiveType primitive, GLenum& mode_out);
  IndexBufferProvider& index_buffers_;
  GLenum last_error_ = GL_NO_ERROR;
};

}  // namespace rex::graphics::gles
