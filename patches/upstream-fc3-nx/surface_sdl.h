#pragma once

#include <SDL3/SDL.h>

#include <rex/ui/surface.h>

namespace rex::ui {

// Portable SDL window surface used by presentation providers such as EGL/GLES
// that bind directly to SDL_Window and do not need a platform-native X11,
// Wayland, Win32, or Metal surface handle.
class SdlWindowSurface final : public Surface {
 public:
  explicit SdlWindowSurface(SDL_Window* window) : window_(window) {}

  TypeIndex GetType() const override { return kTypeIndex_SdlWindow; }
  SDL_Window* window() const { return window_; }

 protected:
  bool GetSizeImpl(uint32_t& width_out, uint32_t& height_out) const override {
    if (!window_) {
      width_out = 0;
      height_out = 0;
      return false;
    }
    int width = 0;
    int height = 0;
    if (!SDL_GetWindowSizeInPixels(window_, &width, &height) || width <= 0 || height <= 0) {
      width_out = 0;
      height_out = 0;
      return false;
    }
    width_out = static_cast<uint32_t>(width);
    height_out = static_cast<uint32_t>(height);
    return true;
  }

 private:
  SDL_Window* window_ = nullptr;  // borrowed; owned by WindowSDL
};

}  // namespace rex::ui
