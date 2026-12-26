#pragma once

#include <memory>
#include <string>
#include <thread>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include <rex/ui/graphics_provider.h>

namespace rex::ui::gles {

// Headless EGL provider for the guest GPU worker. Presentation is deliberately
// not advertised until an EGLSurface can be connected to the runtime Surface
// lifecycle without bypassing SDL's UI-thread ownership rules.
class GlesEglProvider final : public GraphicsProvider {
 public:
  static std::unique_ptr<GlesEglProvider> Create(bool with_presentation);
  ~GlesEglProvider() override;

  GlesEglProvider(const GlesEglProvider&) = delete;
  GlesEglProvider& operator=(const GlesEglProvider&) = delete;

  bool MakeCurrent();
  bool ClearCurrent();
  bool IsInitialized() const { return display_ != EGL_NO_DISPLAY && context_ != EGL_NO_CONTEXT; }
  const std::string& egl_version() const { return egl_version_; }
  const std::string& gl_version() const { return gl_version_; }
  const std::string& renderer() const { return renderer_; }

  std::unique_ptr<Presenter> CreatePresenter(
      Presenter::HostGpuLossCallback host_gpu_loss_callback =
          Presenter::FatalErrorHostGpuLossCallback) override;
  std::unique_ptr<ImmediateDrawer> CreateImmediateDrawer() override;

 private:
  GlesEglProvider() = default;
  bool Initialize();
  void Reset();

  EGLDisplay display_ = EGL_NO_DISPLAY;
  EGLContext context_ = EGL_NO_CONTEXT;
  EGLSurface pbuffer_ = EGL_NO_SURFACE;
  bool display_initialized_ = false;
  std::string egl_version_;
  std::string gl_version_;
  std::string renderer_;
  std::thread::id current_thread_{};
};

}  // namespace rex::ui::gles
