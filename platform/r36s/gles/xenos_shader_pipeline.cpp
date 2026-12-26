#include "xenos_shader_pipeline.h"

#include <rex/graphics/pipeline/shader/spirv_translator.h>

#include <cstring>
#include <limits>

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

bool GlesXenosShaderPipeline::CopySpirv(const Shader::Translation& translation,
                                        std::vector<uint32_t>& words,
                                        std::string& diagnostic) {
  words.clear();
  const auto& binary = translation.translated_binary();
  if (!translation.is_valid() || !translation.is_translated()) {
    diagnostic = "upstream Xenos shader translation is not valid and complete";
    return false;
  }
  if (binary.size() < 5 * sizeof(uint32_t) ||
      binary.size() % sizeof(uint32_t) != 0) {
    diagnostic = "upstream shader translation is not a complete SPIR-V word stream";
    return false;
  }
  const size_t word_count = binary.size() / sizeof(uint32_t);
  if (word_count > words.max_size()) {
    diagnostic = "upstream SPIR-V translation exceeds host vector limits";
    return false;
  }
  words.resize(word_count);
  std::memcpy(words.data(), binary.data(), binary.size());
  if (words.front() != 0x07230203u) {
    words.clear();
    diagnostic = "upstream Xenos translator did not produce SPIR-V";
    return false;
  }
  return true;
}

bool GlesXenosShaderPipeline::TranslateAndLink(
    const Shader::Translation& vertex_translation,
    const Shader::Translation& fragment_translation,
    const GlesShaderLimits& limits, GlesShaderProgramCache& cache,
    GlesXenosProgram& output, std::string& diagnostic) const {
  output = {};
  diagnostic.clear();

  const Shader& vertex_shader = vertex_translation.shader();
  const Shader& fragment_shader = fragment_translation.shader();
  if (vertex_shader.type() != xenos::ShaderType::kVertex ||
      fragment_shader.type() != xenos::ShaderType::kPixel) {
    diagnostic = "Xenos shader pair has invalid stage ordering";
    return false;
  }

  std::vector<uint32_t> vertex_spirv;
  std::vector<uint32_t> fragment_spirv;
  if (!CopySpirv(vertex_translation, vertex_spirv, diagnostic) ||
      !CopySpirv(fragment_translation, fragment_spirv, diagnostic)) {
    return false;
  }

  output.key.vertex_ucode_hash = vertex_shader.ucode_data_hash();
  output.key.vertex_modification = vertex_translation.modification();
  output.key.pixel_ucode_hash = fragment_shader.ucode_data_hash();
  output.key.pixel_modification = fragment_translation.modification();
  return TranslateSpirvAndLink(vertex_spirv, fragment_spirv, output.key, limits,
                               cache, output, diagnostic);
}

bool GlesXenosShaderPipeline::TranslateSpirvAndLink(
    const std::vector<uint32_t>& vertex_spirv,
    const std::vector<uint32_t>& fragment_spirv, const GlesProgramKey& key,
    const GlesShaderLimits& limits, GlesShaderProgramCache& cache,
    GlesXenosProgram& output, std::string& diagnostic) const {
  output = {};
  diagnostic.clear();
  if (!translator_.Translate(vertex_spirv, spv::ExecutionModelVertex, limits,
                             output.vertex, diagnostic)) {
    diagnostic = "vertex SPIR-V to GLSL ES translation failed: " + diagnostic;
    return false;
  }
  if (!translator_.Translate(fragment_spirv, spv::ExecutionModelFragment, limits,
                             output.fragment, diagnostic)) {
    diagnostic = "fragment SPIR-V to GLSL ES translation failed: " + diagnostic;
    output = {};
    return false;
  }
  output.key = key;
  if (!cache.GetOrCreate(output.key, output.vertex, output.fragment,
                         output.handle, diagnostic)) {
    diagnostic = "GLES program creation for translated Xenos shaders failed: " + diagnostic;
    output = {};
    return false;
  }
  return true;
}

}  // namespace rex::graphics::gles
