#include "shared_memory.h"

namespace rex::graphics::gles {

bool GlesSharedMemory::Initialize() {
  if (initialized_) {
    return false;
  }
  InitializeCommon();
  initialized_ = true;
  return true;
}

void GlesSharedMemory::Shutdown(bool from_destructor) {
  if (!initialized_) {
    return;
  }
  initialized_ = false;
  if (!from_destructor) {
    ShutdownCommon();
  }
}

bool GlesSharedMemory::UploadRanges(
    const std::vector<std::pair<uint32_t, uint32_t>>& upload_page_ranges) {
  // The GLES backend currently reads guest data through memory_.TranslatePhysical
  // and uploads only the ranges needed by each resource. Mark the requested
  // pages valid here so the upstream SharedMemory invalidation/watch machinery
  // remains authoritative without allocating a giant GPU mirror.
  for (const auto& range : upload_page_ranges) {
    if (!range.second) {
      continue;
    }
    const uint32_t start = range.first << page_size_log2();
    const uint32_t length = range.second << page_size_log2();
    MakeRangeValid(start, length, false);
  }
  return true;
}

}  // namespace rex::graphics::gles
