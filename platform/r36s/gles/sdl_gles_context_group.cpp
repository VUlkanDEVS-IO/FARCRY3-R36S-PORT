#include "sdl_gles_context_group.h"

#include <cstdio>
#include <utility>

namespace rex::graphics::gles {

SdlGlesContextGroup::~SdlGlesContextGroup() {
  std::string diagnostic;
  if (!Shutdown(diagnostic) && !diagnostic.empty()) {
    std::fprintf(stderr, "GLES context group: %s\n", diagnostic.c_str());
  }
}

bool SdlGlesContextGroup::CheckMainThread(std::string& diagnostic) const {
  if (!SDL_IsMainThread() ||
      (main_thread_ != std::thread::id{} && main_thread_ != std::this_thread::get_id())) {
    diagnostic = "SDL GLES share group operations must run on its SDL main thread";
    return false;
  }
  return true;
}

bool SdlGlesContextGroup::Initialize(std::string& diagnostic) {
  diagnostic.clear();
  if (!SDL_IsMainThread()) {
    diagnostic = "SDL GLES share group must be initialized on the SDL main thread";
    return false;
  }
  if (root_.IsCreated() || root_window_) {
    diagnostic = "SDL GLES share group is already initialized";
    return false;
  }
  if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0) {
    diagnostic = "SDL video subsystem must be initialized before creating the GLES share group";
    return false;
  }

  main_thread_ = std::this_thread::get_id();
  root_window_ = SDL_CreateWindow("R36S GLES share root", 1, 1,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  if (!root_window_) {
    diagnostic = std::string("SDL_CreateWindow for GLES share root failed: ") + SDL_GetError();
    main_thread_ = {};
    return false;
  }

  if (!root_.Create(root_window_, false, diagnostic)) {
    SDL_DestroyWindow(root_window_);
    root_window_ = nullptr;
    main_thread_ = {};
    return false;
  }
  if (!root_.ReleaseCurrent(diagnostic)) {
    std::string destroy_diagnostic;
    root_.Destroy(destroy_diagnostic);
    SDL_DestroyWindow(root_window_);
    root_window_ = nullptr;
    main_thread_ = {};
    if (!destroy_diagnostic.empty()) diagnostic += "; " + destroy_diagnostic;
    return false;
  }
  return true;
}

bool SdlGlesContextGroup::CreateSharedContext(SDL_Window* target_window,
                                              SdlGlesContext& context,
                                              std::string& diagnostic) {
  diagnostic.clear();
  if (!CheckMainThread(diagnostic)) return false;
  if (!root_.IsCreated() || !root_window_) {
    diagnostic = "SDL GLES share group is not initialized";
    return false;
  }
  if (!target_window) {
    diagnostic = "SDL GLES child context requires a target SDL_Window";
    return false;
  }
  if ((SDL_GetWindowFlags(target_window) & SDL_WINDOW_OPENGL) == 0) {
    diagnostic = "target SDL_Window was not created with SDL_WINDOW_OPENGL";
    return false;
  }
  if (context.IsCreated()) {
    diagnostic = "target SDL GLES context is already created";
    return false;
  }

  if (!root_.MakeCurrent(diagnostic)) return false;
  if (!context.Create(target_window, true, diagnostic)) {
    std::string restore_diagnostic;
    if (root_.MakeCurrent(restore_diagnostic)) {
      root_.ReleaseCurrent(restore_diagnostic);
    }
    return false;
  }

  if (!context.ReleaseCurrent(diagnostic)) {
    std::string child_destroy_diagnostic;
    context.Destroy(child_destroy_diagnostic);
    std::string root_diagnostic;
    if (root_.MakeCurrent(root_diagnostic)) root_.ReleaseCurrent(root_diagnostic);
    if (!child_destroy_diagnostic.empty()) diagnostic += "; " + child_destroy_diagnostic;
    if (!root_diagnostic.empty()) diagnostic += "; " + root_diagnostic;
    return false;
  }

  if (!root_.MakeCurrent(diagnostic)) {
    std::string child_destroy_diagnostic;
    context.Destroy(child_destroy_diagnostic);
    if (!child_destroy_diagnostic.empty()) diagnostic += "; " + child_destroy_diagnostic;
    return false;
  }
  if (!root_.ReleaseCurrent(diagnostic)) {
    std::string child_destroy_diagnostic;
    context.Destroy(child_destroy_diagnostic);
    if (!child_destroy_diagnostic.empty()) diagnostic += "; " + child_destroy_diagnostic;
    return false;
  }

  ++child_context_count_;
  return true;
}

bool SdlGlesContextGroup::DestroySharedContext(SdlGlesContext& context,
                                               std::string& diagnostic) {
  diagnostic.clear();
  if (!CheckMainThread(diagnostic)) return false;
  if (!context.IsCreated()) return true;
  if (child_context_count_ == 0) {
    diagnostic = "SDL GLES share group child context accounting underflow";
    return false;
  }
  if (!context.Destroy(diagnostic)) return false;
  --child_context_count_;
  return true;
}

bool SdlGlesContextGroup::Shutdown(std::string& diagnostic) {
  diagnostic.clear();
  if (!root_window_ && !root_.IsCreated()) {
    main_thread_ = {};
    return true;
  }
  if (!CheckMainThread(diagnostic)) return false;
  if (child_context_count_ != 0) {
    diagnostic = "cannot destroy SDL GLES share group while child contexts remain";
    return false;
  }
  if (root_.IsCreated() && !root_.Destroy(diagnostic)) return false;
  if (root_window_) {
    SDL_DestroyWindow(root_window_);
    root_window_ = nullptr;
  }
  main_thread_ = {};
  return true;
}

}  // namespace rex::graphics::gles
