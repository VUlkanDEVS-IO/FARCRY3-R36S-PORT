#include "sdl_gles_context.h"
#include <algorithm>
#include <mutex>
#include "gles_version.h"

namespace rex::graphics::gles {
namespace {
std::mutex& ContextCreationMutex() {
  static std::mutex mutex;
  return mutex;
}
bool SetAttribute(SDL_GLAttr attr, int value, std::string& diagnostic) {
  if (SDL_GL_SetAttribute(attr, value)) return true;
  diagnostic = std::string("SDL_GL_SetAttribute failed: ") + SDL_GetError();
  return false;
}
std::string GlString(GLenum name) {
  const auto* value = glGetString(name);
  return value ? reinterpret_cast<const char*>(value) : std::string{};
}
void QueryInteger(GLenum name, GLint& out) {
  out = 0; glGetIntegerv(name, &out); if (out < 0) out = 0;
}
void QueryInteger64(GLenum name, GLint64& out) {
  out = 0; glGetInteger64v(name, &out); if (out < 0) out = 0;
}
}  // namespace

bool SdlGlesCapabilities::HasExtension(const char* extension) const {
  return extension && *extension &&
         std::find(extensions.begin(), extensions.end(), extension) != extensions.end();
}
SdlGlesContext::~SdlGlesContext() {
  // Explicit teardown is required: SDL context destruction is a main-thread
  // operation and cannot safely be hidden in an arbitrary-thread destructor.
}
bool SdlGlesContext::Create(SDL_Window* window, bool share_with_current,
                           std::string& diagnostic) {
  diagnostic.clear();
  if (!SDL_IsMainThread()) {
    diagnostic = "SDL GLES context creation must run on SDL's main thread"; return false;
  }
  if (!window) { diagnostic = "SDL GLES context requires a non-null window"; return false; }
  std::lock_guard<std::mutex> state_lock(state_mutex_);
  if (context_) { diagnostic = "SDL GLES context is already created"; return false; }
  if (share_with_current && !SDL_GL_GetCurrentContext()) {
    diagnostic = "shared context requested without a current share context"; return false;
  }
  // SDL GL attributes are process-global pending state. Serialize the complete
  // attribute/create sequence so another provider cannot interleave it.
  std::lock_guard<std::mutex> creation_lock(ContextCreationMutex());
  if (!SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES, diagnostic) ||
      !SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3, diagnostic) ||
      !SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2, diagnostic) ||
      !SetAttribute(SDL_GL_DOUBLEBUFFER, 1, diagnostic) ||
      !SetAttribute(SDL_GL_DEPTH_SIZE, 24, diagnostic) ||
      !SetAttribute(SDL_GL_STENCIL_SIZE, 8, diagnostic) ||
      !SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, share_with_current ? 1 : 0,
                    diagnostic)) return false;
  context_ = SDL_GL_CreateContext(window);
  if (!context_) {
    diagnostic = std::string("SDL_GL_CreateContext failed: ") + SDL_GetError();
    return false;
  }
  window_ = window;
  current_thread_ = std::this_thread::get_id();
  if (!QueryCapabilities(diagnostic)) {
    SDL_GL_MakeCurrent(window_, nullptr);
    SDL_GL_DestroyContext(context_);
    context_ = nullptr; window_ = nullptr; current_thread_ = {};
    return false;
  }
  (void)SDL_GL_SetSwapInterval(0);
  return true;
}
bool SdlGlesContext::MakeCurrent(std::string& diagnostic) {
  diagnostic.clear();
  std::lock_guard<std::mutex> lock(state_mutex_);
  if (!context_ || !window_) { diagnostic = "context is not created"; return false; }
  const auto caller = std::this_thread::get_id();
  if (current_thread_ != std::thread::id{} && current_thread_ != caller) {
    diagnostic = "context is still current on another thread"; return false;
  }
  if (SDL_GL_GetCurrentContext() == context_) { current_thread_ = caller; return true; }
  if (!SDL_GL_MakeCurrent(window_, context_)) {
    diagnostic = std::string("SDL_GL_MakeCurrent failed: ") + SDL_GetError(); return false;
  }
  current_thread_ = caller;
  return true;
}
bool SdlGlesContext::ReleaseCurrent(std::string& diagnostic) {
  diagnostic.clear();
  std::lock_guard<std::mutex> lock(state_mutex_);
  if (!context_ || !window_) { diagnostic = "context is not created"; return false; }
  if (current_thread_ != std::this_thread::get_id() ||
      SDL_GL_GetCurrentContext() != context_) {
    diagnostic = "context release attempted by a non-owner thread"; return false;
  }
  if (!SDL_GL_MakeCurrent(window_, nullptr)) {
    diagnostic = std::string("SDL_GL_MakeCurrent(NULL) failed: ") + SDL_GetError(); return false;
  }
  current_thread_ = {};
  return true;
}
bool SdlGlesContext::Destroy(std::string& diagnostic) {
  diagnostic.clear();
  if (!SDL_IsMainThread()) {
    diagnostic = "SDL_GL_DestroyContext must run on SDL's main thread"; return false;
  }
  std::lock_guard<std::mutex> lock(state_mutex_);
  if (!context_) { window_ = nullptr; current_thread_ = {}; return true; }
  if (current_thread_ != std::thread::id{} || SDL_GL_GetCurrentContext() == context_) {
    diagnostic = "release the GLES context on its owner thread before destruction"; return false;
  }
  if (!SDL_GL_DestroyContext(context_)) {
    diagnostic = std::string("SDL_GL_DestroyContext failed: ") + SDL_GetError(); return false;
  }
  context_ = nullptr; window_ = nullptr; capabilities_ = {};
  return true;
}
bool SdlGlesContext::IsCreated() const {
  std::lock_guard<std::mutex> lock(state_mutex_); return context_ != nullptr;
}
bool SdlGlesContext::IsCurrentOnThisThread() const {
  std::lock_guard<std::mutex> lock(state_mutex_);
  return context_ && current_thread_ == std::this_thread::get_id() &&
         SDL_GL_GetCurrentContext() == context_;
}
bool SdlGlesContext::QueryCapabilities(std::string& diagnostic) {
  capabilities_ = {};
  while (glGetError() != GL_NO_ERROR) {}
  capabilities_.vendor = GlString(GL_VENDOR);
  capabilities_.renderer = GlString(GL_RENDERER);
  capabilities_.version = GlString(GL_VERSION);
  capabilities_.shading_language_version = GlString(GL_SHADING_LANGUAGE_VERSION);
  if (!ParseGlesVersion(capabilities_.version, capabilities_.major_version,
                        capabilities_.minor_version) ||
      !GlesVersionAtLeast(capabilities_.major_version, capabilities_.minor_version, 3, 2)) {
    diagnostic = "OpenGL ES 3.2 is required; driver reported '" + capabilities_.version + "'";
    return false;
  }
  QueryInteger(GL_MAX_VERTEX_ATTRIBS, capabilities_.max_vertex_attributes);
  QueryInteger(GL_MAX_UNIFORM_BUFFER_BINDINGS, capabilities_.max_uniform_buffer_bindings);
  QueryInteger64(GL_MAX_UNIFORM_BLOCK_SIZE, capabilities_.max_uniform_block_size);
  QueryInteger(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, capabilities_.max_vertex_texture_units);
  QueryInteger(GL_MAX_TEXTURE_IMAGE_UNITS, capabilities_.max_fragment_texture_units);
  QueryInteger(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, capabilities_.max_combined_texture_units);
  QueryInteger(GL_MAX_DRAW_BUFFERS, capabilities_.max_draw_buffers);
  QueryInteger(GL_MAX_SAMPLES, capabilities_.max_samples);
  QueryInteger(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, capabilities_.max_vertex_storage_blocks);
  QueryInteger(GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS, capabilities_.max_fragment_storage_blocks);
  QueryInteger(GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS,
               capabilities_.max_combined_storage_blocks);
  QueryInteger64(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, capabilities_.max_storage_block_size);
  QueryInteger(GL_MAX_IMAGE_UNITS, capabilities_.max_image_units);
  QueryInteger(GL_MAX_VERTEX_IMAGE_UNIFORMS, capabilities_.max_vertex_image_uniforms);
  QueryInteger(GL_MAX_FRAGMENT_IMAGE_UNIFORMS, capabilities_.max_fragment_image_uniforms);
  QueryInteger(GL_MAX_COMBINED_IMAGE_UNIFORMS, capabilities_.max_combined_image_uniforms);
  GLint count = 0;
  QueryInteger(GL_NUM_EXTENSIONS, count);
  for (GLint i = 0; i < count; ++i) {
    const auto* name = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i));
    if (name) capabilities_.extensions.emplace_back(reinterpret_cast<const char*>(name));
  }
  const GLenum error = glGetError();
  if (error != GL_NO_ERROR) {
    diagnostic = "GLES capability query failed with GL error " + std::to_string(error);
    return false;
  }
  if (capabilities_.max_vertex_attributes < 1 ||
      capabilities_.max_uniform_buffer_bindings < 1 ||
      capabilities_.max_combined_texture_units < 1) {
    diagnostic = "GLES context reported unusable vertex, UBO, or texture limits";
    return false;
  }
  return true;
}
}  // namespace rex::graphics::gles
