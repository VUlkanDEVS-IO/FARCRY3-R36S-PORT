#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <unistd.h>

using SDL_Window = struct SDL_Window;
using SDL_GLContext = void*;
using Uint32 = unsigned int;
static void* sdl = nullptr;
template<class T> T sym(const char* n) { return reinterpret_cast<T>(dlsym(sdl, n)); }

int main() {
  sdl = dlopen("libSDL3.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!sdl) { std::fprintf(stderr, "dlopen SDL3: %s\n", dlerror()); return 2; }
  auto init = sym<int(*)(Uint32)>("SDL_Init");
  auto create = sym<SDL_Window*(*)(const char*,int,int,Uint32)>("SDL_CreateWindow");
  auto glctx = sym<SDL_GLContext(*)(SDL_Window*)>("SDL_GL_CreateContext");
  auto swap = sym<void(*)(SDL_Window*)>("SDL_GL_SwapWindow");
  auto getproc = sym<void*(*)(const char*)>("SDL_GL_GetProcAddress");
  auto err = sym<const char*(*)()>("SDL_GetError");
  auto quit = sym<void(*)()>("SDL_Quit");
  if (!init || !create || !glctx || !swap || !getproc || !err || !quit) {
    std::fprintf(stderr, "SDL3 symbols missing: %s\n", err ? err() : "missing API"); return 3;
  }
  if (!init(0x00000020u)) { std::fprintf(stderr, "SDL_Init: %s\n", err()); return 4; }
  SDL_Window* w = create("R36S SDL3 GLES runtime probe",640,480,0x00000002u);
  if (!w) { std::fprintf(stderr, "SDL_CreateWindow: %s\n",err()); quit(); return 5; }
  SDL_GLContext c = glctx(w);
  if (!c) { std::fprintf(stderr, "SDL_GL_CreateContext: %s\n",err()); quit(); return 6; }
  using ClearColor = void(*)(float,float,float,float);
  using Clear = void(*)(unsigned int);
  using GetString = const unsigned char*(*)(unsigned int);
  auto clearColor = reinterpret_cast<ClearColor>(getproc("glClearColor"));
  auto clear = reinterpret_cast<Clear>(getproc("glClear"));
  auto getString = reinterpret_cast<GetString>(getproc("glGetString"));
  if (!clearColor || !clear || !getString) { std::fprintf(stderr,"GLES entry points unavailable\n"); quit(); return 7; }
  const unsigned char* version=getString(0x1F02);
  const unsigned char* renderer=getString(0x1F01);
  std::printf("GL_VERSION=%s\nGL_RENDERER=%s\n",version?reinterpret_cast<const char*>(version):"unknown",renderer?reinterpret_cast<const char*>(renderer):"unknown");
  for(int i=0;i<180;i++){ clearColor(0.05f,0.12f,0.22f,1.0f); clear(0x00004000u); swap(w); usleep(16667); }
  std::puts("SDL3_GLES_PROBE=PASS"); quit(); return 0;
}
