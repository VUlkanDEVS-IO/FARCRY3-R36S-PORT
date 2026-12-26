#include <cstdint>
#include <iostream>
#include "../gles_version.h"

namespace {
bool Check(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << message << '\n'; return false;
}
}
int main() {
  using rex::graphics::gles::GlesVersionAtLeast;
  using rex::graphics::gles::ParseGlesVersion;
  uint32_t major = 0, minor = 0;
  if (!Check(ParseGlesVersion("OpenGL ES 3.2 V@145.0", major, minor), "parse GLES 3.2") ||
      !Check(major == 3 && minor == 2, "GLES 3.2 values") ||
      !Check(GlesVersionAtLeast(major, minor, 3, 2), "GLES 3.2 minimum") ||
      !Check(!GlesVersionAtLeast(major, minor, 3, 3), "GLES 3.3 minimum")) return 1;
  if (!Check(ParseGlesVersion("OpenGL ES 3.10 Mesa", major, minor), "parse GLES 3.10") ||
      !Check(major == 3 && minor == 10, "GLES 3.10 values") ||
      !Check(GlesVersionAtLeast(major, minor, 3, 2), "GLES 3.10 comparison")) return 1;
  if (!Check(ParseGlesVersion("OpenGL ES-CM 1.1", major, minor), "parse ES-CM") ||
      !Check(major == 1 && minor == 1, "ES-CM values") ||
      !Check(!GlesVersionAtLeast(major, minor, 3, 2), "ES-CM rejected")) return 1;
  if (!Check(!ParseGlesVersion("OpenGL ES unknown", major, minor), "reject unknown") ||
      !Check(major == 0 && minor == 0, "clear outputs on failure") ||
      !Check(!ParseGlesVersion("OpenGL ES 3.", major, minor), "reject truncated")) return 1;
  return 0;
}
