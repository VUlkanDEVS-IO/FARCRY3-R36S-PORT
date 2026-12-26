#include "shader_translator.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "usage: r36s_gles_shader_translator_test <shader.spv>\n";
    return 2;
  }

  std::ifstream file(argv[1], std::ios::binary);
  if (!file) {
    std::cerr << "could not open SPIR-V fixture\n";
    return 2;
  }
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
  if (bytes.empty() || (bytes.size() % sizeof(uint32_t)) != 0) {
    std::cerr << "invalid SPIR-V fixture size\n";
    return 2;
  }
  std::vector<uint32_t> words(bytes.size() / sizeof(uint32_t));
  std::memcpy(words.data(), bytes.data(), bytes.size());

  rex::graphics::gles::GlesShaderLimits limits;
  limits.uniform_buffer_bindings = 8;
  limits.storage_buffer_bindings = 8;
  limits.texture_units = 16;
  limits.image_units = 4;
  limits.fixup_clipspace = true;

  rex::graphics::gles::GlesTranslatedShader translated;
  std::string diagnostic;
  rex::graphics::gles::GlesShaderTranslator translator;
  if (!translator.Translate(words, spv::ExecutionModelVertex, limits, translated, diagnostic)) {
    std::cerr << "translation failed: " << diagnostic << '\n';
    return 1;
  }

  if (translated.source.find("#version 320 es") == std::string::npos) {
    std::cerr << "output is not GLSL ES 3.20\n";
    return 1;
  }
  if (translated.bindings.size() != 1 ||
      translated.bindings[0].kind != rex::graphics::gles::GlesShaderResourceKind::kUniformBuffer ||
      translated.bindings[0].descriptor_set != 1 ||
      translated.bindings[0].source_binding != 0 ||
      translated.bindings[0].gl_binding != 0) {
    std::cerr << "uniform buffer binding remap is incorrect\n";
    return 1;
  }

  std::cout << "GLSL ES 3.20 translation passed; UBO set 1/binding 0 remapped to GL binding 0\n";
  return 0;
}
