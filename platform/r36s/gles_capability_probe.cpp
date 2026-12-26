#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

#ifndef GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_FAST_SIZE_EXT
#define GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_FAST_SIZE_EXT 0x8F63
#endif
#ifndef GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_SIZE_EXT
#define GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_SIZE_EXT 0x8F67
#endif
#ifndef GL_FRAGMENT_SHADER_FRAMEBUFFER_FETCH_MRT_ARM
#define GL_FRAGMENT_SHADER_FRAMEBUFFER_FETCH_MRT_ARM 0x8F66
#endif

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

template <typename Function>
static Function LoadSymbol(void* library, const char* name) {
  return reinterpret_cast<Function>(dlsym(library, name));
}

struct EglApi {
  decltype(&eglQueryString) query_string = nullptr;
  decltype(&eglGetProcAddress) get_proc_address = nullptr;
  decltype(&eglInitialize) initialize = nullptr;
  decltype(&eglGetError) get_error = nullptr;
  decltype(&eglBindAPI) bind_api = nullptr;
  decltype(&eglChooseConfig) choose_config = nullptr;
  decltype(&eglCreatePbufferSurface) create_pbuffer_surface = nullptr;
  decltype(&eglCreateContext) create_context = nullptr;
  decltype(&eglMakeCurrent) make_current = nullptr;
  decltype(&eglDestroyContext) destroy_context = nullptr;
  decltype(&eglDestroySurface) destroy_surface = nullptr;
  decltype(&eglTerminate) terminate = nullptr;
};

struct GlesApi {
  decltype(&glGetString) get_string = nullptr;
  decltype(&glGetStringi) get_string_i = nullptr;
  decltype(&glGetIntegerv) get_integer = nullptr;
  decltype(&glGetBooleanv) get_boolean = nullptr;
  decltype(&glGetInteger64v) get_integer_64 = nullptr;
  decltype(&glGetError) get_error = nullptr;
};

static void PrintGlInt(const GlesApi& gl, const char* name, GLenum pname) {
  GLint value = 0;
  gl.get_integer(pname, &value);
  std::printf("%s=%d\n", name, value);
}

static void PrintGlInt64(const GlesApi& gl, const char* name, GLenum pname) {
  GLint64 value = 0;
  gl.get_integer_64(pname, &value);
  std::printf("%s=%lld\n", name, static_cast<long long>(value));
}

int main() {
  std::puts("R36S EGL/GLES capability probe (GBM pbuffer; no KMS modeset)");

  // Resolve the device vendor libraries dynamically. The executable links only
  // libc/libdl, so the target's Mali EGL/GLES implementation is selected at run time.
  void* egl_library = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!egl_library) {
    std::printf("RESULT=EGL_LIBRARY_LOAD_FAILED: %s\n", dlerror());
    return 1;
  }
  void* gles_library = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
  if (!gles_library) {
    std::printf("RESULT=GLES_LIBRARY_LOAD_FAILED: %s\n", dlerror());
    return 2;
  }

  EglApi egl;
  egl.query_string = LoadSymbol<decltype(egl.query_string)>(egl_library, "eglQueryString");
  egl.get_proc_address =
      LoadSymbol<decltype(egl.get_proc_address)>(egl_library, "eglGetProcAddress");
  egl.initialize = LoadSymbol<decltype(egl.initialize)>(egl_library, "eglInitialize");
  egl.get_error = LoadSymbol<decltype(egl.get_error)>(egl_library, "eglGetError");
  egl.bind_api = LoadSymbol<decltype(egl.bind_api)>(egl_library, "eglBindAPI");
  egl.choose_config = LoadSymbol<decltype(egl.choose_config)>(egl_library, "eglChooseConfig");
  egl.create_pbuffer_surface =
      LoadSymbol<decltype(egl.create_pbuffer_surface)>(egl_library, "eglCreatePbufferSurface");
  egl.create_context = LoadSymbol<decltype(egl.create_context)>(egl_library, "eglCreateContext");
  egl.make_current = LoadSymbol<decltype(egl.make_current)>(egl_library, "eglMakeCurrent");
  egl.destroy_context =
      LoadSymbol<decltype(egl.destroy_context)>(egl_library, "eglDestroyContext");
  egl.destroy_surface =
      LoadSymbol<decltype(egl.destroy_surface)>(egl_library, "eglDestroySurface");
  egl.terminate = LoadSymbol<decltype(egl.terminate)>(egl_library, "eglTerminate");

  GlesApi gl;
  gl.get_string = LoadSymbol<decltype(gl.get_string)>(gles_library, "glGetString");
  gl.get_string_i = LoadSymbol<decltype(gl.get_string_i)>(gles_library, "glGetStringi");
  gl.get_integer = LoadSymbol<decltype(gl.get_integer)>(gles_library, "glGetIntegerv");
  gl.get_boolean = LoadSymbol<decltype(gl.get_boolean)>(gles_library, "glGetBooleanv");
  gl.get_integer_64 = LoadSymbol<decltype(gl.get_integer_64)>(gles_library, "glGetInteger64v");
  gl.get_error = LoadSymbol<decltype(gl.get_error)>(gles_library, "glGetError");

  if (!egl.query_string || !egl.get_proc_address || !egl.initialize || !egl.get_error ||
      !egl.bind_api || !egl.choose_config || !egl.create_pbuffer_surface ||
      !egl.create_context || !egl.make_current || !egl.destroy_context ||
      !egl.destroy_surface || !egl.terminate || !gl.get_string || !gl.get_string_i ||
      !gl.get_integer || !gl.get_boolean || !gl.get_integer_64 || !gl.get_error) {
    std::puts("RESULT=EGL_GLES_REQUIRED_SYMBOL_MISSING");
    return 3;
  }

  const char* client_extensions = egl.query_string(EGL_NO_DISPLAY, EGL_EXTENSIONS);
  std::printf("EGL_CLIENT_EXTENSIONS=%s\n",
              client_extensions ? client_extensions : "(unavailable)");

  void* gbm_library = dlopen("libgbm.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!gbm_library) {
    std::printf("RESULT=NO_GBM_LIBRARY: %s\n", dlerror());
    return 10;
  }
  auto create_gbm_device = LoadSymbol<GbmCreateDevice>(gbm_library, "gbm_create_device");
  auto destroy_gbm_device = LoadSymbol<GbmDestroyDevice>(gbm_library, "gbm_device_destroy");
  if (!create_gbm_device || !destroy_gbm_device) {
    std::puts("RESULT=GBM_SYMBOLS_MISSING");
    return 11;
  }

  const int drm_fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
  if (drm_fd < 0) {
    std::printf("RESULT=DRM_CARD_OPEN_FAILED errno=%d\n", errno);
    return 12;
  }
  gbm_device* gbm = create_gbm_device(drm_fd);
  if (!gbm) {
    std::printf("RESULT=GBM_DEVICE_CREATE_FAILED errno=%d\n", errno);
    close(drm_fd);
    return 13;
  }

  auto get_platform_display =
      reinterpret_cast<GetPlatformDisplayProc>(
          egl.get_proc_address("eglGetPlatformDisplayEXT"));
  if (!get_platform_display) {
    std::puts("RESULT=EGL_PLATFORM_DISPLAY_EXT_UNAVAILABLE");
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 14;
  }

  EGLDisplay display = get_platform_display(EGL_PLATFORM_GBM_KHR, gbm, nullptr);
  if (display == EGL_NO_DISPLAY) {
    std::printf("RESULT=EGL_GBM_DISPLAY_FAILED egl_error=0x%04x\n", egl.get_error());
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 15;
  }

  EGLint egl_major = 0;
  EGLint egl_minor = 0;
  if (!egl.initialize(display, &egl_major, &egl_minor)) {
    std::printf("RESULT=EGL_INITIALIZE_FAILED egl_error=0x%04x\n", egl.get_error());
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 16;
  }
  std::printf("EGL_VERSION=%d.%d\n", egl_major, egl_minor);
  const char* egl_vendor = egl.query_string(display, EGL_VENDOR);
  const char* egl_version = egl.query_string(display, EGL_VERSION);
  const char* egl_extensions = egl.query_string(display, EGL_EXTENSIONS);
  std::printf("EGL_VENDOR=%s\n", egl_vendor ? egl_vendor : "(null)");
  std::printf("EGL_DISPLAY_VERSION=%s\n", egl_version ? egl_version : "(null)");
  std::printf("EGL_DISPLAY_EXTENSIONS=%s\n",
              egl_extensions ? egl_extensions : "(unavailable)");

  if (!egl.bind_api(EGL_OPENGL_ES_API)) {
    std::printf("RESULT=EGL_BIND_ES_API_FAILED egl_error=0x%04x\n", egl.get_error());
    egl.terminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 17;
  }

  const EGLint config_attributes[] = {
      EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
      EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
      EGL_NONE};
  EGLConfig config = nullptr;
  EGLint config_count = 0;
  if (!egl.choose_config(display, config_attributes, &config, 1, &config_count) ||
      config_count == 0) {
    std::printf("RESULT=EGL_CONFIG_FAILED egl_error=0x%04x\n", egl.get_error());
    egl.terminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 18;
  }

  const EGLint pbuffer_attributes[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
  EGLSurface surface = egl.create_pbuffer_surface(display, config, pbuffer_attributes);
  if (surface == EGL_NO_SURFACE) {
    std::printf("RESULT=EGL_PBUFFER_FAILED egl_error=0x%04x\n", egl.get_error());
    egl.terminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 19;
  }

  const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLContext context = egl.create_context(display, config, EGL_NO_CONTEXT, context_attributes);
  if (context == EGL_NO_CONTEXT) {
    std::printf("RESULT=EGL_ES3_CONTEXT_FAILED egl_error=0x%04x\n", egl.get_error());
    egl.destroy_surface(display, surface);
    egl.terminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 20;
  }

  if (!egl.make_current(display, surface, surface, context)) {
    std::printf("RESULT=EGL_MAKE_CURRENT_FAILED egl_error=0x%04x\n", egl.get_error());
    egl.destroy_context(display, context);
    egl.destroy_surface(display, surface);
    egl.terminate(display);
    destroy_gbm_device(gbm);
    close(drm_fd);
    return 21;
  }

  const auto print_gl_string = [&gl](const char* label, GLenum name) {
    const GLubyte* value = gl.get_string(name);
    std::printf("%s=%s\n", label, value ? reinterpret_cast<const char*>(value) : "(null)");
  };
  print_gl_string("GL_VERSION", GL_VERSION);
  print_gl_string("GL_VENDOR", GL_VENDOR);
  print_gl_string("GL_RENDERER", GL_RENDERER);
  print_gl_string("GLSL_VERSION", GL_SHADING_LANGUAGE_VERSION);

  PrintGlInt(gl, "GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS", GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS);
  PrintGlInt(gl, "GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS", GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS);
  PrintGlInt(gl, "GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS", GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS);
  PrintGlInt(gl, "GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS", GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS);
  PrintGlInt64(gl, "GL_MAX_SHADER_STORAGE_BLOCK_SIZE", GL_MAX_SHADER_STORAGE_BLOCK_SIZE);
  PrintGlInt(gl, "GL_MAX_UNIFORM_BUFFER_BINDINGS", GL_MAX_UNIFORM_BUFFER_BINDINGS);
  PrintGlInt(gl, "GL_MAX_COMBINED_UNIFORM_BLOCKS", GL_MAX_COMBINED_UNIFORM_BLOCKS);
  PrintGlInt64(gl, "GL_MAX_UNIFORM_BLOCK_SIZE", GL_MAX_UNIFORM_BLOCK_SIZE);
  PrintGlInt(gl, "GL_MAX_TEXTURE_IMAGE_UNITS", GL_MAX_TEXTURE_IMAGE_UNITS);
  PrintGlInt(gl, "GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS", GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS);
  PrintGlInt(gl, "GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS", GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS);
  PrintGlInt(gl, "GL_MAX_IMAGE_UNITS", GL_MAX_IMAGE_UNITS);
  PrintGlInt(gl, "GL_MAX_VERTEX_IMAGE_UNIFORMS", GL_MAX_VERTEX_IMAGE_UNIFORMS);
  PrintGlInt(gl, "GL_MAX_FRAGMENT_IMAGE_UNIFORMS", GL_MAX_FRAGMENT_IMAGE_UNIFORMS);
  PrintGlInt(gl, "GL_MAX_VERTEX_ATTRIBS", GL_MAX_VERTEX_ATTRIBS);
  PrintGlInt(gl, "GL_MAX_DRAW_BUFFERS", GL_MAX_DRAW_BUFFERS);
  PrintGlInt(gl, "GL_MAX_COLOR_ATTACHMENTS", GL_MAX_COLOR_ATTACHMENTS);
  PrintGlInt(gl, "GL_MAX_SAMPLES", GL_MAX_SAMPLES);

  GLint extension_count = 0;
  gl.get_integer(GL_NUM_EXTENSIONS, &extension_count);
  std::printf("GL_EXTENSION_COUNT=%d\n", extension_count);
  bool has_pixel_local_storage = false;
  bool has_arm_framebuffer_fetch = false;
  for (GLint i = 0; i < extension_count; ++i) {
    const GLubyte* extension = gl.get_string_i(GL_EXTENSIONS, static_cast<GLuint>(i));
    if (extension) {
      const char* name = reinterpret_cast<const char*>(extension);
      std::printf("GL_EXTENSION=%s\n", name);
      has_pixel_local_storage |=
          std::strcmp(name, "GL_EXT_shader_pixel_local_storage") == 0;
      has_arm_framebuffer_fetch |=
          std::strcmp(name, "GL_ARM_shader_framebuffer_fetch") == 0;
    }
  }
  if (has_pixel_local_storage) {
    PrintGlInt(gl, "GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_FAST_SIZE_EXT",
               GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_FAST_SIZE_EXT);
    PrintGlInt(gl, "GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_SIZE_EXT",
               GL_MAX_SHADER_PIXEL_LOCAL_STORAGE_SIZE_EXT);
  }
  if (has_arm_framebuffer_fetch) {
    GLboolean mrt = GL_FALSE;
    gl.get_boolean(GL_FRAGMENT_SHADER_FRAMEBUFFER_FETCH_MRT_ARM, &mrt);
    std::printf("GL_FRAGMENT_SHADER_FRAMEBUFFER_FETCH_MRT_ARM=%u\n",
                static_cast<unsigned>(mrt));
  }

  const GLenum gl_error = gl.get_error();
  std::printf("GL_FINAL_ERROR=0x%04x\n", gl_error);
  std::puts("RESULT=EGL_GLES_CONTEXT_OK");

  egl.make_current(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  egl.destroy_context(display, context);
  egl.destroy_surface(display, surface);
  egl.terminate(display);
  destroy_gbm_device(gbm);
  close(drm_fd);
  return gl_error == GL_NO_ERROR ? 0 : 22;
}
