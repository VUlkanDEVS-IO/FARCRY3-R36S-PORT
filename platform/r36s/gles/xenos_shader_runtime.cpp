#include "xenos_shader_pipeline.h"

#include <rex/graphics/pipeline/shader/spirv_translator.h>

namespace rex::graphics::gles {

bool GlesXenosShaderPipeline::TranslateAnalyzedAndLink(
    ::rex::graphics::SpirvShaderTranslator& xenos_translator,
    Shader::Translation& vertex_translation, Shader::Translation& fragment_translation,
    const GlesShaderLimits& limits, GlesShaderProgramCache& cache,
    GlesXenosProgram& output, std::string& diagnostic) const {
  output = {};
  diagnostic.clear();
  if (!xenos_translator.TranslateAnalyzedShader(vertex_translation)) {
    diagnostic = "upstream Xenos vertex shader analysis/translation failed";
    return false;
  }
  if (!xenos_translator.TranslateAnalyzedShader(fragment_translation)) {
    diagnostic = "upstream Xenos fragment shader analysis/translation failed";
    return false;
  }
  return TranslateAndLink(vertex_translation, fragment_translation, limits, cache,
                          output, diagnostic);
}

}  // namespace rex::graphics::gles
