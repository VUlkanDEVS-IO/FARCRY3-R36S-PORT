#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <rex/graphics/pipeline/shader/shader.h>

#include "shader_program.h"
#include "shader_translator.h"

namespace rex::graphics {
class SpirvShaderTranslator;
}

namespace rex::graphics::gles {

// A translated Xenos pair ready for binding by the GLES command processor.
// The GL program handle is owned by GlesShaderProgramCache, not this value.
struct GlesXenosProgram {
  GlesProgramKey key;
  GLuint handle = 0;
  GlesTranslatedShader vertex;
  GlesTranslatedShader fragment;
};

// Connects the upstream Xenos -> SPIR-V Shader::Translation objects to the
// GLES translator and real GL program cache. The caller remains responsible
// for asking the upstream SpirvShaderTranslator to analyze/translate the guest
// shader using the exact per-draw modification before calling this adapter.
class GlesXenosShaderPipeline final {
 public:
  // Performs the pinned upstream Xenos -> SPIR-V translation for each
  // analyzed variant, then converts that SPIR-V to GLSL ES and links it.
  bool TranslateAnalyzedAndLink(::rex::graphics::SpirvShaderTranslator& xenos_translator,
                                Shader::Translation& vertex_translation,
                                Shader::Translation& fragment_translation,
                                const GlesShaderLimits& limits,
                                GlesShaderProgramCache& cache, GlesXenosProgram& output,
                                std::string& diagnostic) const;

  bool TranslateSpirvAndLink(const std::vector<uint32_t>& vertex_spirv,
                             const std::vector<uint32_t>& fragment_spirv,
                             const GlesProgramKey& key, const GlesShaderLimits& limits,
                             GlesShaderProgramCache& cache, GlesXenosProgram& output,
                             std::string& diagnostic) const;

  bool TranslateAndLink(const Shader::Translation& vertex_translation,
                        const Shader::Translation& fragment_translation,
                        const GlesShaderLimits& limits, GlesShaderProgramCache& cache,
                        GlesXenosProgram& output, std::string& diagnostic) const;

 private:
  static bool CopySpirv(const Shader::Translation& translation,
                        std::vector<uint32_t>& words, std::string& diagnostic);
  GlesShaderTranslator translator_;
};

}  // namespace rex::graphics::gles
