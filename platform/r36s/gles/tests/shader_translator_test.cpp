#include "shader_translator.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

bool ReadSpirv(const char* path, std::vector<uint32_t>& words) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::cerr << "could not open SPIR-V fixture: " << path << '\n';
    return false;
  }
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
  if (bytes.empty() || (bytes.size() % sizeof(uint32_t)) != 0) {
    std::cerr << "invalid SPIR-V fixture size: " << path << '\n';
    return false;
  }
  words.resize(bytes.size() / sizeof(uint32_t));
  std::memcpy(words.data(), bytes.data(), bytes.size());
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) {
    std::cerr << "usage: r36s_gles_shader_translator_test <vertex.spv> <fragment.spv> <vertex-image.spv> <fragment-image.spv>\n";
    return 2;
  }

  std::vector<uint32_t> vertex_words;
  std::vector<uint32_t> fragment_words;
  std::vector<uint32_t> vertex_image_words;
  std::vector<uint32_t> fragment_image_words;
  if (!ReadSpirv(argv[1], vertex_words) || !ReadSpirv(argv[2], fragment_words) ||
      !ReadSpirv(argv[3], vertex_image_words) || !ReadSpirv(argv[4], fragment_image_words)) {
    return 2;
  }

  rex::graphics::gles::GlesShaderLimits limits;
  limits.uniform_buffer_bindings = 8;
  limits.storage_buffer_bindings = 35;
  limits.vertex_storage_buffer_bindings = 0;
  limits.fragment_storage_buffer_bindings = 35;
  limits.texture_units = 32;
  limits.vertex_texture_units = 16;
  limits.fragment_texture_units = 16;
  limits.image_units = 8;
  limits.vertex_image_units = 0;
  limits.fragment_image_units = 8;
  limits.fixup_clipspace = true;

  rex::graphics::gles::GlesTranslatedShader vertex;
  rex::graphics::gles::GlesTranslatedShader fragment;
  std::string diagnostic;
  rex::graphics::gles::GlesShaderTranslator translator;

  if (!translator.Translate(vertex_words, spv::ExecutionModelVertex, limits, vertex,
                            diagnostic)) {
    std::cerr << "vertex translation failed: " << diagnostic << '\n';
    return 1;
  }
  if (vertex.source.find("#version 320 es") == std::string::npos) {
    std::cerr << "vertex output is not GLSL ES 3.20\n";
    return 1;
  }
  if (vertex.bindings.size() != 1 ||
      vertex.bindings[0].kind != rex::graphics::gles::GlesShaderResourceKind::kUniformBuffer ||
      vertex.bindings[0].descriptor_set != 1 ||
      vertex.bindings[0].source_binding != 0 ||
      vertex.bindings[0].gl_binding != 0) {
    std::cerr << "uniform buffer binding remap is incorrect\n";
    return 1;
  }

  if (!translator.Translate(fragment_words, spv::ExecutionModelFragment, limits, fragment,
                            diagnostic)) {
    std::cerr << "fragment translation failed: " << diagnostic << '\n';
    return 1;
  }
  if (fragment.source.find("#version 320 es") == std::string::npos ||
      fragment.source.find("sampler2D") == std::string::npos) {
    std::cerr << "fragment output did not produce a combined GLSL ES sampler\n";
    return 1;
  }
  if (fragment.bindings.size() != 1 ||
      fragment.bindings[0].kind != rex::graphics::gles::GlesShaderResourceKind::kSampledImage ||
      fragment.bindings[0].gl_binding != 0) {
    std::cerr << "separate image/sampler combination or texture binding remap failed\n";
    return 1;
  }

  rex::graphics::gles::GlesTranslatedShader vertex_image;
  if (translator.Translate(vertex_image_words, spv::ExecutionModelVertex, limits,
                            vertex_image, diagnostic)) {
    std::cerr << "vertex storage image was accepted despite the measured zero stage limit\n";
    return 1;
  }
  if (diagnostic.find("resource binding limit exceeded") == std::string::npos) {
    std::cerr << "vertex storage image failed for an unexpected reason: " << diagnostic << '\n';
    return 1;
  }

  rex::graphics::gles::GlesTranslatedShader fragment_image;
  if (!translator.Translate(fragment_image_words, spv::ExecutionModelFragment, limits,
                            fragment_image, diagnostic)) {
    std::cerr << "fragment storage image translation failed: " << diagnostic << '\n';
    return 1;
  }
  if (fragment_image.bindings.size() != 1 ||
      fragment_image.bindings[0].kind !=
          rex::graphics::gles::GlesShaderResourceKind::kStorageImage ||
      fragment_image.bindings[0].gl_binding != 0) {
    std::cerr << "fragment storage image binding remap is incorrect\n";
    return 1;
  }

  std::cout << "GLSL ES 3.20 translation passed: UBO, sampler, and stage-specific image limits verified\n";
  return 0;
}
