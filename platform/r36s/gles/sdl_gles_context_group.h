#pragma once

#include <cstddef>
#include <string>
#include <thread>

#include <SDL3/SDL.h>

#include "sdl_gles_context.h"

namespace rex::graphics::gles {

// Main-thread-owned share group for the R36S GLES backend. A hidden root
// context keeps the share group alive; worker and presenter contexts are
// created on SDL's main thread, then transferred independently to their
// owning threads. A single context is never current on two threads.
class SdlGlesContextGroup final {
 public:
  SdlGlesContextGroup() = default;
  ~SdlGlesContextGroup();

  SdlGlesContextGroup(const SdlGlesContextGroup&) = delete;
  SdlGlesContextGroup& operator=(const SdlGlesContextGroup&) = delete;

  bool Initialize(std::string& diagnostic);
  bool CreateSharedContext(SDL_Window* target_window, SdlGlesContext& context,
                           std::string& diagnostic);
  bool DestroySharedContext(SdlGlesContext& context, std::string& diagnostic);
  bool Shutdown(std::string& diagnostic);

  bool IsInitialized() const { return root_.IsCreated(); }
  size_t child_context_count() const { return child_context_count_; }
  const SdlGlesCapabilities& capabilities() const { return root_.capabilities(); }

 private:
  bool CheckMainThread(std::string& diagnostic) const;

  SDL_Window* root_window_ = nullptr;
  SdlGlesContext root_;
  std::thread::id main_thread_{};
  size_t child_context_count_ = 0;
};

}  // namespace rex::graphics::gles
