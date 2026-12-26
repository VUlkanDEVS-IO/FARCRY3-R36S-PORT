#include <cstdlib>
#include <iostream>
#include <string>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include "../shader_program.h"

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

bool Check(bool condition, const char* message) {
  if (condition) {
    return true;
  }
  std::cerr << message << '\n';
  return false;
}

}  // namespace

int main() {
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

  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroyContext(display, context);
  eglDestroySurface(display, surface);
  eglTerminate(display);
  return 0;
}
