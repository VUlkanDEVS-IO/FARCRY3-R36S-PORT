#include "egl_provider.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#include <cstring>

#include <rex/logging.h>

namespace rex::ui::gles {
namespace {

EGLDisplay GetSurfacelessDisplay() {
  const char* extensions = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
  if (!extensions || !std::strstr(extensions, "EGL_EXT_platform_base") ||
      !std::strstr(extensions, "EGL_MESA_platform_surfaceless")) {
    return EGL_NO_DISPLAY;
  }
  auto get_platform_display =
      reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
          eglGetProcAddress("eglGetPlatformDisplayEXT"));
  if (!get_platform_display) {
    return EGL_NO_DISPLAY;
  }
  return get_platform_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
}

}  // namespace

std::unique_ptr<GlesEglProvider> GlesEglProvider::Create(bool with_presentation) {
  if (with_presentation) {
    REXLOG_ERROR(
        "GLES/EGL provider: presentation is not implemented; refusing to create a "
        "partially functional presenter");
    return nullptr;
  }

  std::unique_ptr<GlesEglProvider> provider(new GlesEglProvider());
  if (!provider->Initialize()) {
    return nullptr;
  }
  return provider;
}

GlesEglProvider::~GlesEglProvider() { Reset(); }

bool GlesEglProvider::Initialize() {
  display_ = GetSurfacelessDisplay();
  if (display_ == EGL_NO_DISPLAY) {
    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  }
  if (display_ == EGL_NO_DISPLAY) {
    REXLOG_ERROR("GLES/EGL provider: no EGL display available (error 0x{:04X})",
                 eglGetError());
    return false;
  }

  EGLint major = 0;
  EGLint minor = 0;
  if (eglInitialize(display_, &major, &minor) != EGL_TRUE) {
    REXLOG_ERROR("GLES/EGL provider: eglInitialize failed (error 0x{:04X})",
                 eglGetError());
    Reset();
    return false;
  }
  display_initialized_ = true;
  const char* version = eglQueryString(display_, EGL_VERSION);
  egl_version_ = version ? version : "unknown";

  if (eglBindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) {
    REXLOG_ERROR("GLES/EGL provider: eglBindAPI failed (error 0x{:04X})", eglGetError());
    Reset();
    return false;
  }

  const EGLint config_attributes[] = {
      EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
      EGL_RED_SIZE, 8,
      EGL_GREEN_SIZE, 8,
      EGL_BLUE_SIZE, 8,
      EGL_ALPHA_SIZE, 8,
      EGL_DEPTH_SIZE, 24,
      EGL_STENCIL_SIZE, 8,
      EGL_NONE,
  };
  EGLConfig config = nullptr;
  EGLint config_count = 0;
  if (eglChooseConfig(display_, config_attributes, &config, 1, &config_count) != EGL_TRUE ||
      config_count != 1) {
    REXLOG_ERROR("GLES/EGL provider: no EGL config supports GLES 3 and pbuffer surfaces");
    Reset();
    return false;
  }

  const EGLint context_attributes[] = {
      EGL_CONTEXT_MAJOR_VERSION_KHR, 3,
      EGL_CONTEXT_MINOR_VERSION_KHR, 2,
      EGL_NONE,
  };
  context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, context_attributes);
  if (context_ == EGL_NO_CONTEXT) {
    REXLOG_ERROR("GLES/EGL provider: GLES 3.2 context creation failed (error 0x{:04X})",
                 eglGetError());
    Reset();
    return false;
  }

  const EGLint surface_attributes[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
  pbuffer_ = eglCreatePbufferSurface(display_, config, surface_attributes);
  if (pbuffer_ == EGL_NO_SURFACE) {
    REXLOG_ERROR("GLES/EGL provider: pbuffer creation failed (error 0x{:04X})",
                 eglGetError());
    Reset();
    return false;
  }

  if (!MakeCurrent()) {
    Reset();
    return false;
  }

  const auto* gl_version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
  const auto* gl_renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
  gl_version_ = gl_version ? gl_version : "unknown";
  renderer_ = gl_renderer ? gl_renderer : "unknown";
  if (!gl_version || !gl_renderer) {
    REXLOG_ERROR("GLES/EGL provider: context became current but GLES identity query failed");
    Reset();
    return false;
  }

  REXLOG_INFO("GLES/EGL headless context ready: EGL {}, GLES {}, renderer {}",
              egl_version_, gl_version_, renderer_);
  return true;
}

bool GlesEglProvider::MakeCurrent() {
  if (!IsInitialized() || pbuffer_ == EGL_NO_SURFACE) {
    return false;
  }
  if (eglMakeCurrent(display_, pbuffer_, pbuffer_, context_) != EGL_TRUE) {
    REXLOG_ERROR("GLES/EGL provider: eglMakeCurrent failed (error 0x{:04X})", eglGetError());
    return false;
  }
  return true;
}

bool GlesEglProvider::ClearCurrent() {
  if (display_ == EGL_NO_DISPLAY) {
    return true;
  }
  if (eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT) != EGL_TRUE) {
    REXLOG_ERROR("GLES/EGL provider: releasing current context failed (error 0x{:04X})",
                 eglGetError());
    return false;
  }
  return true;
}

void GlesEglProvider::Reset() {
  if (display_ != EGL_NO_DISPLAY) {
    eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (pbuffer_ != EGL_NO_SURFACE) {
      eglDestroySurface(display_, pbuffer_);
      pbuffer_ = EGL_NO_SURFACE;
    }
    if (context_ != EGL_NO_CONTEXT) {
      eglDestroyContext(display_, context_);
      context_ = EGL_NO_CONTEXT;
    }
    if (display_initialized_) {
      eglTerminate(display_);
      display_initialized_ = false;
    }
    display_ = EGL_NO_DISPLAY;
  }
  egl_version_.clear();
  gl_version_.clear();
  renderer_.clear();
}

std::unique_ptr<Presenter> GlesEglProvider::CreatePresenter(
    Presenter::HostGpuLossCallback host_gpu_loss_callback) {
  (void)host_gpu_loss_callback;
  return nullptr;
}

std::unique_ptr<ImmediateDrawer> GlesEglProvider::CreateImmediateDrawer() {
  return nullptr;
}

}  // namespace rex::ui::gles
