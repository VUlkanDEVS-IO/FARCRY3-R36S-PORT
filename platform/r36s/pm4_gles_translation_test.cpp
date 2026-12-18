// CPU-side conformance test: real PM4 Type-3 DRAW_INDX_2 packet -> GLES draw command.
// The sink records the GLES command instead of issuing GL calls. This proves
// packet decoding and backend translation independently of the Mali driver.
#include <cstdint>
#include <cstdio>
#include <vector>
#include <string>

namespace {
constexpr uint32_t kPacketType3 = 3;
constexpr uint32_t kPm4DrawIndx2 = 0x36;
constexpr uint32_t kGlPoints = 0x0000;
constexpr uint32_t kGlLines = 0x0001;
constexpr uint32_t kGlLineStrip = 0x0003;
constexpr uint32_t kGlTriangles = 0x0004;
constexpr uint32_t kGlTriangleStrip = 0x0005;
constexpr uint32_t kGlTriangleFan = 0x0006;
constexpr uint32_t kGlUnsignedShort = 0x1403;
constexpr uint32_t kGlUnsignedInt = 0x1405;

struct GlesDraw {
  uint32_t mode = 0;
  uint32_t count = 0;
  bool indexed = false;
  uint32_t index_type = 0;
  uint32_t index_address = 0;
  uint32_t index_bytes = 0;
  uint32_t index_swap = 0;
};

bool PrimitiveToGles(uint32_t xenos_primitive, uint32_t& mode) {
  switch (xenos_primitive) {
    case 0x01: mode = kGlPoints; return true;       // POINT_LIST
    case 0x02: mode = kGlLines; return true;        // LINE_LIST
    case 0x03: mode = kGlLineStrip; return true;    // LINE_STRIP
    case 0x04: mode = kGlTriangles; return true;    // TRIANGLE_LIST
    case 0x05: mode = kGlTriangleFan; return true;  // TRIANGLE_FAN
    case 0x06: mode = kGlTriangleStrip; return true;// TRIANGLE_STRIP
    default: return false; // Do not silently reinterpret unsupported Xenos modes.
  }
}

bool DecodeDrawIndx2(const std::vector<uint32_t>& packet, GlesDraw& out,
                     std::string& error) {
  if (packet.empty()) { error = "empty packet"; return false; }
  const uint32_t header = packet[0];
  const uint32_t packet_type = header >> 30;
  const uint32_t opcode = (header >> 8) & 0x7F;
  const uint32_t payload_dwords = ((header >> 16) & 0x3FFF) + 1;
  if (packet_type != kPacketType3 || opcode != kPm4DrawIndx2) {
    error = "not a Type-3 PM4_DRAW_INDX_2 packet"; return false;
  }
  if (packet.size() != payload_dwords + 1) {
    error = "payload length does not match PM4 header"; return false;
  }

  const uint32_t initiator = packet[1];
  const uint32_t primitive = initiator & 0x3F;
  const uint32_t source_select = (initiator >> 6) & 0x3;
  const uint32_t index_size = (initiator >> 11) & 0x1;
  const uint32_t index_count = (initiator >> 16) & 0xFFFF;
  if (!PrimitiveToGles(primitive, out.mode)) {
    error = "unsupported Xenos primitive type"; return false;
  }
  if (index_count == 0) { error = "zero-index draw"; return false; }
  out.count = index_count;

  // These are the same source_select values used by Xenos::SourceSelect.
  if (source_select == 2) { // kAutoIndex -> glDrawArrays
    if (payload_dwords != 1) {
      error = "unexpected extra payload for auto-index draw"; return false;
    }
    out.indexed = false;
    return true;
  }
  if (source_select == 0) { // kDMA -> glDrawElements, with Xenos DMA metadata
    if (payload_dwords != 3) {
      error = "DMA draw must contain initiator, VGT_DMA_BASE and VGT_DMA_SIZE";
      return false;
    }
    const uint32_t dma_base = packet[2];
    const uint32_t dma_size = packet[3];
    const uint32_t num_words = dma_size & 0x00FFFFFF;
    const uint32_t swap_mode = dma_size >> 30;
    const uint32_t bytes_per_index = index_size ? 4 : 2;
    const uint64_t byte_length = uint64_t(num_words) * bytes_per_index;
    const uint64_t required = uint64_t(index_count) * bytes_per_index;
    if (byte_length < required) {
      error = "DMA index buffer shorter than draw index count"; return false;
    }
    out.indexed = true;
    out.index_type = index_size ? kGlUnsignedInt : kGlUnsignedShort;
    out.index_address = dma_base & ~(bytes_per_index - 1);
    out.index_bytes = static_cast<uint32_t>(byte_length);
    out.index_swap = swap_mode;
    return true;
  }
  error = "immediate/unknown Xenos index source is not supported by this first backend slice";
  return false;
}

bool Check(bool condition, const char* label) {
  std::printf("%s=%s\n", label, condition ? "PASS" : "FAIL");
  return condition;
}
} // namespace

int main() {
  // Header: Type 3, opcode 0x36, one payload DWORD.
  // Initiator: TRIANGLE_LIST(4), AUTO_INDEX(2), 3 indices.
  const std::vector<uint32_t> auto_index = {0xC0003600u, 0x00030084u};
  GlesDraw draw{};
  std::string error;
  bool ok = DecodeDrawIndx2(auto_index, draw, error);
  bool pass = Check(ok, "PM4_TYPE3_OPCODE_0x36_DECODE");
  pass &= Check(ok && draw.mode == kGlTriangles, "XENOS_TRIANGLE_LIST_TO_GL_TRIANGLES");
  pass &= Check(ok && !draw.indexed && draw.count == 3, "AUTO_INDEX_TO_GL_DRA​​W_ARRAYS");
  if (!ok) std::printf("DECODE_ERROR=%s\n", error.c_str());

  // DMA form: 3 payload DWORDs, uint16 indices, base 0x00102000,
  // 3 words -> 6 bytes, enough for three indices.
  const std::vector<uint32_t> dma = {
      0xC0023600u, 0x00030004u, 0x00102000u, 0x00000003u};
  GlesDraw indexed{};
  error.clear();
  bool dma_ok = DecodeDrawIndx2(dma, indexed, error);
  pass &= Check(dma_ok, "PM4_DMA_DRAW_DECODE");
  pass &= Check(dma_ok && indexed.indexed && indexed.mode == kGlTriangles &&
                    indexed.count == 3 && indexed.index_type == kGlUnsignedShort &&
                    indexed.index_address == 0x00102000u && indexed.index_bytes == 6,
                "DMA_TO_GL_DRAWELEMENTS_ARGUMENTS");
  if (!dma_ok) std::printf("DMA_DECODE_ERROR=%s\n", error.c_str());

  // Negative case: packet claims 3 payload words but carries only one.
  const std::vector<uint32_t> truncated = {0xC0023600u, 0x00030084u};
  GlesDraw rejected{};
  error.clear();
  const bool malformed_rejected = !DecodeDrawIndx2(truncated, rejected, error);
  pass &= Check(malformed_rejected, "TRUNCATED_PM4_PACKET_REJECTED");

  std::puts(pass ? "PM4_TO_GLES_TRANSLATION_TEST=PASS"
                 : "PM4_TO_GLES_TRANSLATION_TEST=FAIL");
  std::puts("GPU_SUBMISSION=NOT_PERFORMED (CPU decoder/sink conformance test)");
  return pass ? 0 : 1;
}
