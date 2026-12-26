#include <dlfcn.h>

#include <cstdio>

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: %s <librexgpu-xenos.so> <fixture.ucode>\n", argv[0]);
    return 2;
  }
  void* library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    std::fprintf(stderr, "dlopen failed: %s\n", dlerror());
    return 3;
  }
  using FixtureTest = int (*)(const char*);
  dlerror();
  auto test = reinterpret_cast<FixtureTest>(
      dlsym(library, "rexgpu_xenos_vertex_fetch_fixture_test"));
  const char* symbol_error = dlerror();
  if (symbol_error || !test) {
    std::fprintf(stderr, "fixture test symbol unavailable: %s\n",
                 symbol_error ? symbol_error : "null function pointer");
    dlclose(library);
    return 4;
  }
  const int result = test(argv[2]);
  dlclose(library);
  return result;
}
