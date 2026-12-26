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
  last_error_ = glGetError();
  if (last_error_ != GL_NO_ERROR) {
    // Do not attribute an earlier GL failure to this draw.
    return false;
  }

  PrimitiveProcessor::ProcessingResult draw{};
  if (!primitive_processor.Process(draw)) {
    return false;
  }

  // GLES currently has no Xenos tessellation translation. Never reinterpret
  // patch control points as ordinary vertices.
  if (draw.host_vertex_shader_type != Shader::HostVertexShaderType::kVertex) {
    // Tessellation, point-sprite expansion and rectangle expansion all need
    // shader variants that the current GLES shader pipeline does not provide.
    last_error_ = GL_INVALID_OPERATION;
    return false;
  }

  GLenum mode = GL_NONE;
  if (!ToGlTopology(draw.host_primitive_type, mode)) {
    last_error_ = GL_INVALID_ENUM;
    return false;
  }
  if (draw.host_draw_vertex_count == 0) {
    return true;
  }
  if (draw.host_draw_vertex_count >
      static_cast<uint32_t>(std::numeric_limits<GLsizei>::max())) {
    last_error_ = GL_INVALID_VALUE;
    return false;
  }

  const bool indexed =
      draw.index_buffer_type != PrimitiveProcessor::ProcessedIndexBufferType::kNone;
  GLuint element_buffer = 0;
  std::uintptr_t byte_offset = 0;
  GLenum index_type = GL_UNSIGNED_SHORT;
  if (indexed) {
    if (draw.host_index_format == xenos::IndexFormat::kInt16) {
      index_type = GL_UNSIGNED_SHORT;
    } else if (draw.host_index_format == xenos::IndexFormat::kInt32) {
      index_type = GL_UNSIGNED_INT;
    } else {
      last_error_ = GL_INVALID_ENUM;
      return false;
    }
    if (!index_buffers_.Resolve(draw, element_buffer, byte_offset) || element_buffer == 0) {
      last_error_ = GL_INVALID_OPERATION;
      return false;
    }
  }

  // Primitive restart in GLES 3 uses the fixed maximum value for the selected
  // index type. PrimitiveProcessor guarantees that its reset value is exactly
  // 0xFFFF or 0xFFFFFFFF and never enables it for list topologies.
  const GLboolean restart_was_enabled = glIsEnabled(GL_PRIMITIVE_RESTART_FIXED_INDEX);
  GLint previous_element_buffer = 0;
  if (indexed) {
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &previous_element_buffer);
  }

  if (draw.host_primitive_reset_enabled) {
    glEnable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
  } else {
    glDisable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
  }

  if (indexed) {
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, element_buffer);
    glDrawElements(mode, static_cast<GLsizei>(draw.host_draw_vertex_count), index_type,
                   reinterpret_cast<const void*>(byte_offset));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(previous_element_buffer));
  } else {
    glDrawArrays(mode, 0, static_cast<GLsizei>(draw.host_draw_vertex_count));
  }

  if (restart_was_enabled) {
    glEnable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
  } else {
    glDisable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
  }

  last_error_ = glGetError();
  return last_error_ == GL_NO_ERROR;
}

}  // namespace rex::graphics::gles
