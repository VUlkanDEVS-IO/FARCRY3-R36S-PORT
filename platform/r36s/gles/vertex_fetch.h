#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <GLES3/gl3.h>
#include <rex/graphics/pipeline/shader/shader.h>
#include <rex/graphics/register_file.h>
#include <rex/memory.h>

namespace rex::graphics::gles {

// A per-draw, CPU-staged vertex stream. The caller supplies a conservative
// [min_vertex, min_vertex + vertex_count) range derived from the processed
// indices. Only bytes touched by the shader's active attributes are copied.
struct GlesVertexAttributeLocation {
  uint32_t guest_fetch_instruction_index = UINT32_MAX;
  GLuint gl_location = 0;
};

struct GlesVertexAttribute {
  GLuint location = 0;
  GLint components = 0;
  GLenum type = GL_FLOAT;
  GLboolean normalized = GL_FALSE;
  bool integer = false;
  uint32_t offset_bytes = 0;  // Offset in the decoded float4 output stream.
  uint32_t source_offset_bytes = 0;  // Offset in the original Xenos vertex record.
  uint32_t element_size_bytes = 0;  // Bytes read from the original Xenos record.
};

struct GlesVertexBinding {
  GLuint buffer = 0;
  uint32_t min_vertex = 0;
  uint32_t vertex_count = 0;
  uint32_t stride_bytes = 0;
  // Indexed draws need this base-vertex adjustment to address the compact
  // upload. Shader-visible guest vertex-index preservation is a separate
  // uniform/builtin translation concern and must be handled by the caller.
  GLint base_vertex = 0;
  // Add to the GLES vertex ID to reconstruct the original Xenos vertex index.
  uint32_t guest_vertex_index_bias = 0;
  std::vector<GlesVertexAttribute> attributes;
};

class GlesVertexFetch final {
 public:
  GlesVertexFetch(const RegisterFile& registers, memory::Memory& memory)
      : registers_(registers), guest_memory_(memory) {}
  ~GlesVertexFetch();

  GlesVertexFetch(const GlesVertexFetch&) = delete;
  GlesVertexFetch& operator=(const GlesVertexFetch&) = delete;

  // Builds GLES attribute formats from the upstream parsed Xenos shader
  // metadata, validates the fetch constant/range and uploads only the active
  // vertex span. Unsupported Xenos formats/endian modes fail closed.
  bool Upload(const Shader::VertexBinding& source,
              std::span<const GlesVertexAttributeLocation> locations,
              uint32_t min_vertex, uint32_t vertex_count, GlesVertexBinding& output,
              std::string& diagnostic);

  // Must be called with the intended VAO bound. glVertexAttribPointer captures
  // the uploaded VBO into that VAO's attribute state.
  bool Bind(const GlesVertexBinding& binding, std::string& diagnostic) const;

  // Delete per-frame VBOs while a GLES context is current.
  void EndFrame();
  void Shutdown();

 private:
  static bool DescribeAttribute(const Shader::VertexBinding::Attribute& source,
                                std::span<const GlesVertexAttributeLocation> locations,
                                uint32_t output_attribute_index,
                                GlesVertexAttribute& output, std::string& diagnostic);
  static bool TransformEndian(uint8_t* data, size_t size, xenos::Endian endian);
  static bool CalculateUploadRange(uint32_t min_vertex, uint32_t vertex_count,
                                   uint32_t stride_bytes, uint32_t max_attribute_end,
                                   uint64_t fetch_size_bytes, uint64_t& offset_out,
                                   size_t& size_out);

  const RegisterFile& registers_;
  memory::Memory& guest_memory_;
  std::vector<GLuint> frame_buffers_;
};

}  // namespace rex::graphics::gles
