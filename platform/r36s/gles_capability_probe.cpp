#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x00000040
#endif
#ifndef EGL_PLATFORM_GBM_KHR
#define EGL_PLATFORM_GBM_KHR 0x31D7
#endif

struct gbm_device;

using GetPlatformDisplayProc = EGLDisplay (EGLAPIENTRYP)(EGLenum, void*, const EGLint*);
using GbmCreateDevice = gbm_device* (*)(int);
using GbmDestroyDevice = void (*)(gbm_device*);

static void PrintGlInt(const char* name, GLenum pname) {
  GLint value = 0;
  glGetIntegerv(pname, &value);
  std::printf("%s=%d\n", name, value);
}

static void PrintGlInt64(const char* name, GLenum pname) {
  GLint64 value = 0;
  glGetInteger64v(pname, &value);
  std::printf("%s=%lld\n", name, static_cast<long long>(value));
}

int main() {
  std::puts("R36S EGL/GLES capability probe (GBM pbuffer; no KMS modeset)");
  const char* client_extensions = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
  std::printf("EGL_CLIENT_EXTENSIONS=%s\n",
              client_extensions ? client_extensions : "(unavailable)");

  void* gbm_library = dlopen("libgbm.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!gbm_library) {
    std::printf("RESULT=NO_GBM_LIBRARY: %s\n", dlerror());
    return 10;
  }
  auto create_gbm_device =
      reinterpret_cast<GbmCreateDevice>(dlsym(gbm_library, "gbm_create_device"));
  auto destroy_gbm_device =
      reinterpret_cast<GbmDestroyDevice>(dlsym(gbm_library, "gbm_device_destroy"));
  if (!create_gbm_device || !destroy_gbm_device) {
    std::puts("RESULT=GBM_SYMBOLS_MISSING");
    dlclose(gbm_library);
    return 11;
  }

  const int drm_fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
  if (drm_fd < 0) {
    std::printf("RESULT=DRM_CARD_OPEN_FAILED errno=%d\n", errno);
    dlclose(gbm_library);
    return 12;
  }
  gbm_device* gbm = create_gbm_device(drm_fd);
  if (!gbm) {
    std::printf("RESULT=GBM_DEVICE_CREATE_FAILED errno=%d\n", errno);
    close(drm_fd);
    dlclose(gbm_library);
    return 13;
  }

  auto get_platform_display =
      reinterpret_cast<GetPlatformDisplayProc>(
          eglGetProcAddress("eglGetPlatformDisplayEXT"));
  if (!get_platform_display) {
    std::puts("RESULT=EGL_PLATFORM_DISPLAY_EXT_UNAVAILABLE");
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 14;
  }

  EGLDisplay display = get_platform_display(EGL_PLATFORM_GBM_KHR, gbm, nullptr);
  if (display == EGL_NO_DISPLAY) {
    std::printf("RESULT=EGL_GBM_DISPLAY_FAILED egl_error=0x%04x\n", eglGetError());
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 15;
  }

  EGLint egl_major = 0;
  EGLint egl_minor = 0;
  if (!eglInitialize(display, &egl_major, &egl_minor)) {
    std::printf("RESULT=EGL_INITIALIZE_FAILED egl_error=0x%04x\n", eglGetError());
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 16;
  }
  std::printf("EGL_VERSION=%d.%d\n", egl_major, egl_minor);
  const char* egl_vendor = eglQueryString(display, EGL_VENDOR);
  const char* egl_version = eglQueryString(display, EGL_VERSION);
  const char* egl_extensions = eglQueryString(display, EGL_EXTENSIONS);
  std::printf("EGL_VENDOR=%s\n", egl_vendor ? egl_vendor : "(null)");
  std::printf("EGL_DISPLAY_VERSION=%s\n", egl_version ? egl_version : "(null)");
  std::printf("EGL_DISPLAY_EXTENSIONS=%s\n",
              egl_extensions ? egl_extensions : "(unavailable)");

  if (!eglBindAPI(EGL_OPENGL_ES_API)) {
    std::printf("RESULT=EGL_BIND_ES_API_FAILED egl_error=0x%04x\n", eglGetError());
    eglTerminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 17;
  }

  const EGLint config_attributes[] = {
      EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
      EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
      EGL_NONE};
  EGLConfig config = nullptr;
  EGLint config_count = 0;
  if (!eglChooseConfig(display, config_attributes, &config, 1, &config_count) ||
      config_count == 0) {
    std::printf("RESULT=EGL_CONFIG_FAILED egl_error=0x%04x\n", eglGetError());
    eglTerminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 18;
  }

  const EGLint pbuffer_attributes[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
  EGLSurface surface = eglCreatePbufferSurface(display, config, pbuffer_attributes);
  if (surface == EGL_NO_SURFACE) {
    std::printf("RESULT=EGL_PBUFFER_FAILED egl_error=0x%04x\n", eglGetError());
    eglTerminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 19;
  }

  const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLContext context =
      eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
  if (context == EGL_NO_CONTEXT) {
    std::printf("RESULT=EGL_ES3_CONTEXT_FAILED egl_error=0x%04x\n", eglGetError());
    eglDestroySurface(display, surface);
    eglTerminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 20;
  }

  if (!eglMakeCurrent(display, surface, surface, context)) {
    std::printf("RESULT=EGL_MAKE_CURRENT_FAILED egl_error=0x%04x\n", eglGetError());
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    dlclose(gbm_library);
    return 21;
  }

  const auto print_gl_string = [](const char* label, GLenum name) {
    const GLubyte* value = glGetString(name);
    std::printf("%s=%s\n", label, value ? reinterpret_cast<const char*>(value) : "(null)");
  };
  print_gl_string("GL_VERSION", GL_VERSION);
  print_gl_string("GL_VENDOR", GL_VENDOR);
  print_gl_string("GL_RENDERER", GL_RENDERER);
  print_gl_string("GLSL_VERSION", GL_SHADING_LANGUAGE_VERSION);

  PrintGlInt("GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS", GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS);
  PrintGlInt("GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS", GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS);
  PrintGlInt("GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS", GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS);
  PrintGlInt("GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS", GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS);
  PrintGlInt64("GL_MAX_SHADER_STORAGE_BLOCK_SIZE", GL_MAX_SHADER_STORAGE_BLOCK_SIZE);
  PrintGlInt("GL_MAX_UNIFORM_BUFFER_BINDINGS", GL_MAX_UNIFORM_BUFFER_BINDINGS);
  PrintGlInt("GL_MAX_COMBINED_UNIFORM_BLOCKS", GL_MAX_COMBINED_UNIFORM_BLOCKS);
  PrintGlInt64("GL_MAX_UNIFORM_BLOCK_SIZE", GL_MAX_UNIFORM_BLOCK_SIZE);
  PrintGlInt("GL_MAX_TEXTURE_IMAGE_UNITS", GL_MAX_TEXTURE_IMAGE_UNITS);
  PrintGlInt("GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS", GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS);
  PrintGlInt("GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS", GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS);
  PrintGlInt("GL_MAX_IMAGE_UNITS", GL_MAX_IMAGE_UNITS);
  PrintGlInt("GL_MAX_VERTEX_IMAGE_UNIFORMS", GL_MAX_VERTEX_IMAGE_UNIFORMS);
  PrintGlInt("GL_MAX_FRAGMENT_IMAGE_UNIFORMS", GL_MAX_FRAGMENT_IMAGE_UNIFORMS);
  PrintGlInt("GL_MAX_VERTEX_ATTRIBS", GL_MAX_VERTEX_ATTRIBS);
  PrintGlInt("GL_MAX_DRAW_BUFFERS", GL_MAX_DRAW_BUFFERS);
  PrintGlInt("GL_MAX_COLOR_ATTACHMENTS", GL_MAX_COLOR_ATTACHMENTS);
  PrintGlInt("GL_MAX_SAMPLES", GL_MAX_SAMPLES);

  GLint extension_count = 0;
  glGetIntegerv(GL_NUM_EXTENSIONS, &extension_count);
  std::printf("GL_EXTENSION_COUNT=%d\n", extension_count);
  for (GLint i = 0; i < extension_count; ++i) {
    const GLubyte* extension = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i));
    if (extension) {
      std::printf("GL_EXTENSION=%s\n", reinterpret_cast<const char*>(extension));
    }
  }

  const GLenum gl_error = glGetError();
  std::printf("GL_FINAL_ERROR=0x%04x\n", gl_error);
  std::puts("RESULT=EGL_GLES_CONTEXT_OK");

  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroyContext(display, context);
  eglDestroySurface(display, surface);
  eglTerminate(display);
  destroy_gbm_device(gbm);
  close(drm_fd);
  dlclose(gbm_library);
  return gl_error == GL_NO_ERROR ? 0 : 22;
}
