#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <GLES3/gl32.h>
#include "shader_translator.h"

namespace rex::graphics::gles {

struct GlesProgramKey {
  uint64_t vertex_ucode_hash = 0;
  uint64_t vertex_modification = 0;
  uint64_t pixel_ucode_hash = 0;
  uint64_t pixel_modification = 0;
  friend bool operator==(const GlesProgramKey&, const GlesProgramKey&) = default;
};

struct GlesProgramKeyHash {
  size_t operator()(const GlesProgramKey& key) const noexcept;
};

// GL programs belong to the context current on the calling thread. All methods
// must be called on the serialized GPU thread. Clear() must run before the
// context is released or destroyed.
class GlesShaderProgramCache final {
 public:
  GlesShaderProgramCache() = default;
  ~GlesShaderProgramCache() = default;
  GlesShaderProgramCache(const GlesShaderProgramCache&) = delete;
  GlesShaderProgramCache& operator=(const GlesShaderProgramCache&) = delete;

  // Compiles both already-translated stages and links an actual GLES program.
  // Compilation/link errors are returned to the caller; no placeholder shaders
  // are inserted into the cache.
  bool GetOrCreate(const GlesProgramKey& key, const GlesTranslatedShader& vertex_shader,
                   const GlesTranslatedShader& pixel_shader, GLuint& program_out,
                   std::string& diagnostic);
  void Clear();
  size_t size() const { return programs_.size(); }

 private:
  static bool CompileStage(GLenum stage, const std::string& source, GLuint& shader_out,
                           std::string& diagnostic);
  static std::string GetShaderLog(GLuint shader);
  static std::string GetProgramLog(GLuint program);
  std::unordered_map<GlesProgramKey, GLuint, GlesProgramKeyHash> programs_;
};

}  // namespace rex::graphics::gles
