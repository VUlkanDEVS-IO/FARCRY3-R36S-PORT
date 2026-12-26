#pragma once

#include <vector>

#include <rex/graphics/shared_memory.h>

namespace rex::graphics::gles {

// CPU-visible guest-memory tracker for the initial GLES path. It deliberately
// does not allocate a 512 MiB GPU mirror: index/vertex/texture consumers must
// upload only the ranges they actually use. RequestRange still participates in
// the upstream invalidation and cache-coherency contract.
class GlesSharedMemory final : public SharedMemory {
 public:
  explicit GlesSharedMemory(memory::Memory& memory) : SharedMemory(memory) {}
  ~GlesSharedMemory() override = default;

  bool Initialize();
  void Shutdown(bool from_destructor = false);

 protected:
  bool UploadRanges(
      const std::vector<std::pair<uint32_t, uint32_t>>& upload_page_ranges) override;

 private:
  bool initialized_ = false;
};

}  // namespace rex::graphics::gles
