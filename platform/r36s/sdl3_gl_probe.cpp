#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <dlfcn.h>

struct SDL_Window;
using SDL_GLContext = void*;
using Uint32 = std::uint32_t;
using Uint64 = std::uint64_t;
using SDL_WindowFlags = Uint64;

static constexpr Uint32 SDL_INIT_VIDEO = 0x00000020u;
static constexpr SDL_WindowFlags SDL_WINDOW_OPENGL = 0x0000000000000002ull;
static constexpr int SDL_GL_CONTEXT_MAJOR_VERSION = 17;
static constexpr int SDL_GL_CONTEXT_MINOR_VERSION = 18;
static constexpr int SDL_GL_CONTEXT_PROFILE_MASK = 21;
static constexpr int SDL_GL_CONTEXT_PROFILE_ES = 0x0004;
static constexpr unsigned int GL_COLOR_BUFFER_BIT = 0x00004000u;
static constexpr unsigned int GL_VERSION = 0x1F02u;
static constexpr unsigned int GL_RENDERER = 0x1F01u;

template <typename T>
static T symbol(void* library, const char* name) {
    return reinterpret_cast<T>(dlsym(library, name));
}

int main() {
    std::puts("R36S SDL3 / OpenGL ES runtime probe");
    std::fflush(stdout);

    void* lib = dlopen("libSDL3.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!lib) lib = dlopen("libSDL3.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::printf("FAIL: SDL3 load: %s\n", dlerror());
        return 10;
    }

    using InitFn = bool (*)(Uint32);
    using ErrorFn = const char* (*)();
    using NumDriversFn = int (*)();
    using DriverFn = const char* (*)(int);
    using CurrentDriverFn = const char* (*)();
    using SetAttributeFn = bool (*)(int, int);
    using CreateWindowFn = SDL_Window* (*)(const char*, int, int, SDL_WindowFlags);
    using CreateContextFn = SDL_GLContext (*)(SDL_Window*);
    using SetSwapIntervalFn = bool (*)(int);
    using GetProcAddressFn = void* (*)(const char*);
    using SwapWindowFn = void (*)(SDL_Window*);
    using DestroyContextFn = void (*)(SDL_GLContext);
    using DestroyWindowFn = void (*)(SDL_Window*);
    using QuitFn = void (*)();

    const auto init = symbol<InitFn>(lib, "SDL_Init");
    const auto getError = symbol<ErrorFn>(lib, "SDL_GetError");
    const auto numDrivers = symbol<NumDriversFn>(lib, "SDL_GetNumVideoDrivers");
    const auto getDriver = symbol<DriverFn>(lib, "SDL_GetVideoDriver");
    const auto currentDriver = symbol<CurrentDriverFn>(lib, "SDL_GetCurrentVideoDriver");
    const auto setAttribute = symbol<SetAttributeFn>(lib, "SDL_GL_SetAttribute");
    const auto createWindow = symbol<CreateWindowFn>(lib, "SDL_CreateWindow");
    const auto createContext = symbol<CreateContextFn>(lib, "SDL_GL_CreateContext");
    const auto setSwapInterval = symbol<SetSwapIntervalFn>(lib, "SDL_GL_SetSwapInterval");
    const auto getProcAddress = symbol<GetProcAddressFn>(lib, "SDL_GL_GetProcAddress");
    const auto swapWindow = symbol<SwapWindowFn>(lib, "SDL_GL_SwapWindow");
    const auto destroyContext = symbol<DestroyContextFn>(lib, "SDL_GL_DestroyContext");
    const auto destroyWindow = symbol<DestroyWindowFn>(lib, "SDL_DestroyWindow");
    const auto quit = symbol<QuitFn>(lib, "SDL_Quit");

    if (!init || !getError || !createWindow || !createContext || !getProcAddress ||
        !swapWindow || !destroyContext || !destroyWindow || !quit) {
        std::puts("FAIL: required SDL3 symbols missing");
        dlclose(lib);
        return 11;
    }

    if (numDrivers && getDriver) {
        const int count = numDrivers();
        std::printf("SDL3 video drivers (%d):", count);
        for (int i = 0; i < count; ++i) {
            const char* name = getDriver(i);
            std::printf(" %s", name ? name : "(null)");
        }
        std::puts("");
    }

    if (!init(SDL_INIT_VIDEO)) {
        std::printf("FAIL: SDL_Init(VIDEO): %s\n", getError());
        dlclose(lib);
        return 12;
    }
    std::printf("SDL3 current video driver: %s\n",
                currentDriver && currentDriver() ? currentDriver() : "(unknown)");

    if (setAttribute) {
        setAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        setAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        setAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    }

    SDL_Window* window = createWindow("R36S GPU probe", 640, 480, SDL_WINDOW_OPENGL);
    if (!window) {
        std::printf("FAIL: SDL_CreateWindow: %s\n", getError());
        quit();
        dlclose(lib);
        return 13;
    }

    SDL_GLContext context = createContext(window);
    if (!context) {
        std::printf("FAIL: SDL_GL_CreateContext: %s\n", getError());
        destroyWindow(window);
        quit();
        dlclose(lib);
        return 14;
    }

    if (setSwapInterval) setSwapInterval(0);
    using GetStringFn = const unsigned char* (*)(unsigned int);
    using ClearColorFn = void (*)(float, float, float, float);
    using ClearFn = void (*)(unsigned int);
    using FinishFn = void (*)();
    const auto glGetString = reinterpret_cast<GetStringFn>(getProcAddress("glGetString"));
    const auto glClearColor = reinterpret_cast<ClearColorFn>(getProcAddress("glClearColor"));
    const auto glClear = reinterpret_cast<ClearFn>(getProcAddress("glClear"));
    const auto glFinish = reinterpret_cast<FinishFn>(getProcAddress("glFinish"));

    if (!glGetString || !glClearColor || !glClear || !glFinish) {
        std::puts("FAIL: OpenGL ES entry points unavailable");
        destroyContext(context);
        destroyWindow(window);
        quit();
        dlclose(lib);
        return 15;
    }

    const auto* version = glGetString(GL_VERSION);
    const auto* renderer = glGetString(GL_RENDERER);
    std::printf("GL_VERSION: %s\n", version ? reinterpret_cast<const char*>(version) : "(null)");
    std::printf("GL_RENDERER: %s\n", renderer ? reinterpret_cast<const char*>(renderer) : "(null)");

    constexpr int frames = 180;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i) {
        const float shade = static_cast<float>(i % 60) / 60.0f;
        glClearColor(shade, 0.15f, 0.35f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glFinish();
        swapWindow(window);
    }
    const auto elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    std::printf("PRESENT: %d frames in %.3f s (%.2f FPS)\n",
                frames, elapsed, frames / elapsed);
    std::puts("PASS: SDL3 window + GLES context + frame presentation");
    std::fflush(stdout);

    destroyContext(context);
    destroyWindow(window);
    quit();
    dlclose(lib);
    return 0;
}
