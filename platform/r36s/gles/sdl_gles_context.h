#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <GLES3/gl32.h>
#include <SDL3/SDL.h>

namespace rex::graphics::gles {
struct SdlGlesCapabilities {
  uint32_t major_version = 0, minor_version = 0;
  std::string vendor, renderer, version, shading_language_version;
  std::vector<std::string> extensions;
  GLint max_vertex_attributes = 0, max_uniform_buffer_bindings = 0;
  GLint64 max_uniform_block_size = 0;
  GLint max_vertex_texture_units = 0, max_fragment_texture_units = 0;
  GLint max_combined_texture_units = 0, max_draw_buffers = 0, max_samples = 0;
  GLint max_vertex_storage_blocks = 0, max_fragment_storage_blocks = 0;
  GLint max_combined_storage_blocks = 0;
  GLint64 max_storage_block_size = 0;
  GLint max_image_units = 0, max_vertex_image_uniforms = 0;
  GLint max_fragment_image_uniforms = 0, max_combined_image_uniforms = 0;
  bool HasExtension(const char* extension) const;
};

// Owns an SDL3 GL context, not its window. The window must include
// SDL_WINDOW_OPENGL. Creation/destruction are restricted to SDL's main thread;
// current-context ownership can be transferred to the GPU worker explicitly.
class SdlGlesContext final {
 public:
  SdlGlesContext() = default;
  ~SdlGlesContext();
  SdlGlesContext(const SdlGlesContext&) = delete;
  SdlGlesContext& operator=(const SdlGlesContext&) = delete;

  bool Create(SDL_Window* window, bool share_with_current, std::string& diagnostic);
  bool MakeCurrent(std::string& diagnostic);
  bool ReleaseCurrent(std::string& diagnostic);
  bool Destroy(std::string& diagnostic);
  bool IsCreated() const;
  bool IsCurrentOnThisThread() const;
  const SdlGlesCapabilities& capabilities() const { return capabilities_; }

 private:
  bool QueryCapabilities(std::string& diagnostic);
  SDL_Window* window_ = nullptr;  // borrowed
  SDL_GLContext context_ = nullptr;
  std::thread::id current_thread_{};
  SdlGlesCapabilities capabilities_;
  mutable std::mutex state_mutex_;
};
}  // namespace rex::graphics::gles
