#include "draw_bridge.h"

#include <limits>

namespace rex::graphics::gles {

bool DrawBridge::ToGlTopology(xenos::PrimitiveType primitive, GLenum& mode_out) {
  switch (primitive) {
    case xenos::PrimitiveType::kPointList: mode_out = GL_POINTS; return true;
    case xenos::PrimitiveType::kLineList: mode_out = GL_LINES; return true;
    case xenos::PrimitiveType::kLineStrip: mode_out = GL_LINE_STRIP; return true;
    case xenos::PrimitiveType::kLineLoop: mode_out = GL_LINE_LOOP; return true;
    case xenos::PrimitiveType::kTriangleList: mode_out = GL_TRIANGLES; return true;
    case xenos::PrimitiveType::kTriangleStrip: mode_out = GL_TRIANGLE_STRIP; return true;
    case xenos::PrimitiveType::kTriangleFan: mode_out = GL_TRIANGLE_FAN; return true;
    default: return false;
  }
}

bool DrawBridge::IssueDraw(PrimitiveProcessor& primitive_processor) {
  PrimitiveProcessor::ProcessingResult draw{};
  if (!primitive_processor.Process(draw)) {
    return false;
  }

  GLenum mode = GL_NONE;
  if (!ToGlTopology(draw.host_primitive_type, mode)) {
    return false;
  }
  if (draw.host_draw_vertex_count == 0) {
    return true;
  }
  if (draw.host_draw_vertex_count > static_cast<uint32_t>(std::numeric_limits<GLsizei>::max())) {
    return false;
  }

  if (draw.index_buffer_type == PrimitiveProcessor::ProcessedIndexBufferType::kNone) {
    glDrawArrays(mode, 0, static_cast<GLsizei>(draw.host_draw_vertex_count));
  } else {
    GLuint element_buffer = 0;
    std::uintptr_t byte_offset = 0;
    if (!index_buffers_.Resolve(draw, element_buffer, byte_offset) || element_buffer == 0) {
      return false;
    }
    const GLenum index_type = draw.host_index_format == xenos::IndexFormat::kInt16
                                  ? GL_UNSIGNED_SHORT
                                  : GL_UNSIGNED_INT;
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, element_buffer);
    glDrawElements(mode, static_cast<GLsizei>(draw.host_draw_vertex_count), index_type,
                   reinterpret_cast<const void*>(byte_offset));
  }

  last_error_ = glGetError();
  return last_error_ == GL_NO_ERROR;
}

}  // namespace rex::graphics::gles
