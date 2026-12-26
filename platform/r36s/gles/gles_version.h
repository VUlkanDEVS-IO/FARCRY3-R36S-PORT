#pragma once
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace rex::graphics::gles {
inline bool ParseGlesVersion(std::string_view version, uint32_t& major_out,
                             uint32_t& minor_out) {
  major_out = minor_out = 0;
  for (size_t i = 0; i < version.size(); ++i) {
    if (version[i] < '0' || version[i] > '9') continue;
    size_t major_end = i;
    while (major_end < version.size() && version[major_end] >= '0' &&
           version[major_end] <= '9') ++major_end;
    if (major_end >= version.size() || version[major_end] != '.') {
      i = major_end;
      continue;
    }
    const size_t minor_begin = major_end + 1;
    size_t minor_end = minor_begin;
    while (minor_end < version.size() && version[minor_end] >= '0' &&
           version[minor_end] <= '9') ++minor_end;
    if (minor_end == minor_begin) return false;
    uint32_t major = 0, minor = 0;
    const auto a = std::from_chars(version.data() + i, version.data() + major_end, major);
    const auto b = std::from_chars(version.data() + minor_begin, version.data() + minor_end, minor);
    if (a.ec != std::errc{} || a.ptr != version.data() + major_end ||
        b.ec != std::errc{} || b.ptr != version.data() + minor_end) return false;
    major_out = major;
    minor_out = minor;
    return true;
  }
  return false;
}
inline bool GlesVersionAtLeast(uint32_t major, uint32_t minor,
                               uint32_t required_major, uint32_t required_minor) {
  return major > required_major ||
         (major == required_major && minor >= required_minor);
}
}  // namespace rex::graphics::gles
