#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include "../shader_program.h"
#include "../shader_limits.h"

namespace {

constexpr int kSkip = 77;

EGLDisplay CreateSurfacelessDisplay() {
  auto get_platform_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
      eglGetProcAddress("eglGetPlatformDisplayEXT"));
  if (get_platform_display) {
    EGLDisplay display =
        get_platform_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (display != EGL_NO_DISPLAY) {
      return display;
    }
  }
  return eglGetDisplay(EGL_DEFAULT_DISPLAY);
}

bool ReadSpirv(const char* path, std::vector<uint32_t>& words) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return false;
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
  if (bytes.empty() || (bytes.size() % sizeof(uint32_t)) != 0) return false;
  words.resize(bytes.size() / sizeof(uint32_t));
  std::memcpy(words.data(), bytes.data(), bytes.size());
  return true;
}

bool Check(bool condition, const char* message) {
  if (condition) {
    return true;
  }
  std::cerr << message << '\n';
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::cerr << "usage: r36s_gles_shader_program_test <vertex.spv> <fragment.spv>\\n";
    return 2;
  }
  EGLDisplay display = CreateSurfacelessDisplay();
  if (display == EGL_NO_DISPLAY) {
    std::cout << "SKIP: no EGL display available\n";
    return kSkip;
  }

  EGLint egl_major = 0;
  EGLint egl_minor = 0;
  if (eglInitialize(display, &egl_major, &egl_minor) != EGL_TRUE) {
    std::cout << "SKIP: eglInitialize failed: 0x" << std::hex << eglGetError() << '\n';
    return kSkip;
  }

  if (eglBindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) {
    std::cerr << "eglBindAPI(EGL_OPENGL_ES_API) failed\n";
    eglTerminate(display);
    return 1;
  }

  const EGLint config_attributes[] = {
      EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
      EGL_RED_SIZE, 8,
      EGL_GREEN_SIZE, 8,
      EGL_BLUE_SIZE, 8,
      EGL_ALPHA_SIZE, 8,
      EGL_NONE};
  EGLConfig config = nullptr;
  EGLint config_count = 0;
  if (eglChooseConfig(display, config_attributes, &config, 1, &config_count) != EGL_TRUE ||
      config_count != 1) {
    std::cout << "SKIP: EGL ES3 pbuffer configuration unavailable\n";
    eglTerminate(display);
    return kSkip;
  }

  const EGLint surface_attributes[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
  EGLSurface surface = eglCreatePbufferSurface(display, config, surface_attributes);
  if (surface == EGL_NO_SURFACE) {
    std::cout << "SKIP: EGL pbuffer creation failed: 0x" << std::hex << eglGetError() << '\n';
    eglTerminate(display);
    return kSkip;
  }

  const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
  if (context == EGL_NO_CONTEXT ||
      eglMakeCurrent(display, surface, surface, context) != EGL_TRUE) {
    std::cout << "SKIP: GLES context creation failed: 0x" << std::hex << eglGetError() << '\n';
    if (context != EGL_NO_CONTEXT) {
      eglDestroyContext(display, context);
    }
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return kSkip;
  }

  const auto* version = glGetString(GL_VERSION);
  if (!version) {
    std::cerr << "GLES context did not report GL_VERSION\n";
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }
  std::cout << "EGL " << egl_major << '.' << egl_minor << ", "
            << reinterpret_cast<const char*>(version) << '\n';

  if (std::string(reinterpret_cast<const char*>(version)).find("OpenGL ES 3.2") ==
      std::string::npos) {
    std::cout << "SKIP: test driver does not expose GLES 3.2\n";
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return kSkip;
  }

  const std::string vertex_source = R"(#version 320 es
precision highp float;
layout(location = 0) in vec2 a_position;
void main() {
  gl_Position = vec4(a_position, 0.0, 1.0);
}
)";
  const std::string fragment_source = R"(#version 320 es
precision mediump float;
layout(location = 0) out vec4 out_color;
void main() {
  out_color = vec4(1.0, 0.0, 1.0, 1.0);
}
)";

  rex::graphics::gles::GlesTranslatedShader vertex;
  vertex.source = vertex_source;
  rex::graphics::gles::GlesTranslatedShader fragment;
  fragment.source = fragment_source;

  rex::graphics::gles::GlesShaderProgramCache cache;
  rex::graphics::gles::GlesProgramKey key{0x1234, 0x10, 0x5678, 0x20};
  GLuint first_program = 0;
  std::string diagnostic;
  bool ok = cache.GetOrCreate(key, vertex, fragment, first_program, diagnostic);
  if (!Check(ok, diagnostic.c_str()) ||
      !Check(first_program != 0, "shader program cache returned program zero") ||
      !Check(cache.size() == 1, "successful shader program was not cached")) {
    cache.Clear();
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  GLuint cached_program = 0;
  if (!Check(cache.GetOrCreate(key, vertex, fragment, cached_program, diagnostic),
             "cache lookup unexpectedly failed") ||
      !Check(cached_program == first_program, "cache lookup created a different GL program") ||
      !Check(cache.size() == 1, "cache lookup duplicated a GL program")) {
    cache.Clear();
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  rex::graphics::gles::GlesTranslatedShader invalid_fragment;
  invalid_fragment.source = R"(#version 320 es
precision mediump float;
layout(location = 0) out vec4 out_color;
void main() {
  out_color = vec4(1.0, 0.0, 1.0, 1.0)
}
)";
  GLuint invalid_program = 0;
  const rex::graphics::gles::GlesProgramKey invalid_key{0x1234, 0x11, 0x5678, 0x21};
  const bool invalid_accepted =
      cache.GetOrCreate(invalid_key, vertex, invalid_fragment, invalid_program, diagnostic);
  if (!Check(!invalid_accepted, "invalid GLSL unexpectedly compiled and linked") ||
      !Check(invalid_program == 0, "failed shader compilation returned a GL program") ||
      !Check(!diagnostic.empty(), "failed shader compilation returned no diagnostic") ||
      !Check(cache.size() == 1, "failed shader program polluted the cache")) {
    cache.Clear();
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  cache.Clear();
  if (!Check(cache.size() == 0, "Clear did not empty the program cache")) {
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  // Exercise the complete pipeline: real SPIR-V fixtures -> SPIRV-Cross ->
  // GLSL ES 3.20 -> GLES compile/link -> program cache.
  std::vector<uint32_t> vertex_spirv;
  std::vector<uint32_t> fragment_spirv;
  if (!Check(ReadSpirv(argv[1], vertex_spirv), "could not read vertex SPIR-V fixture") ||
      !Check(ReadSpirv(argv[2], fragment_spirv), "could not read fragment SPIR-V fixture")) {
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  rex::graphics::gles::SdlGlesCapabilities queried_caps;
  glGetIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &queried_caps.max_uniform_buffer_bindings);
  glGetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &queried_caps.max_vertex_texture_units);
  glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &queried_caps.max_fragment_texture_units);
  glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &queried_caps.max_combined_texture_units);
  glGetIntegerv(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, &queried_caps.max_vertex_storage_blocks);
  glGetIntegerv(GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS, &queried_caps.max_fragment_storage_blocks);
  glGetIntegerv(GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS, &queried_caps.max_combined_storage_blocks);
  glGetIntegerv(GL_MAX_IMAGE_UNITS, &queried_caps.max_image_units);
  glGetIntegerv(GL_MAX_VERTEX_IMAGE_UNIFORMS, &queried_caps.max_vertex_image_uniforms);
  glGetIntegerv(GL_MAX_FRAGMENT_IMAGE_UNIFORMS, &queried_caps.max_fragment_image_uniforms);
  auto limits = rex::graphics::gles::MakeGlesShaderLimits(queried_caps);
  // The fixtures need one UBO and one combined sampled image. The resource
  // limits are taken from this active software GLES context rather than fixed
  // desktop GL assumptions.
  rex::graphics::gles::GlesShaderTranslator translator;
  rex::graphics::gles::GlesTranslatedShader translated_vertex;
  rex::graphics::gles::GlesTranslatedShader translated_fragment;
  if (!Check(translator.Translate(vertex_spirv, spv::ExecutionModelVertex, limits,
                                 translated_vertex, diagnostic),
             diagnostic.c_str()) ||
      !Check(translator.Translate(fragment_spirv, spv::ExecutionModelFragment, limits,
                                 translated_fragment, diagnostic),
             diagnostic.c_str())) {
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  GLuint translated_program = 0;
  const rex::graphics::gles::GlesProgramKey translated_key{0xF00D, 0x31, 0xBEEF, 0x41};
  if (!Check(cache.GetOrCreate(translated_key, translated_vertex, translated_fragment,
                               translated_program, diagnostic),
             diagnostic.c_str()) ||
      !Check(translated_program != 0, "translated Xenos-path program returned handle zero")) {
    cache.Clear();
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  cache.Clear();
  if (!Check(cache.size() == 0, "translated shader program cache cleanup failed")) {
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    return 1;
  }

  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroyContext(display, context);
  eglDestroySurface(display, surface);
  eglTerminate(display);
  return 0;
}
