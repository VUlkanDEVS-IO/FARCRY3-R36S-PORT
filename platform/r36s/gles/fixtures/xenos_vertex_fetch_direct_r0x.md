# Xenos vertex-fetch fixture: direct r0.x

This is a nine-dword, little-endian Xenos vertex-shader microcode fixture. It is a minimal parser/translation contract fixture, not a game shader and not GLSL/SPIR-V source.

## Instruction layout

| Dword | Value | Meaning |
|---:|---:|---|
| 0 | `0x00011001` | Control-flow `exece`: execute two instructions at dword address 1; sequence bits mark both as fetch instructions |
| 1 | `0x00002800` | `ControlFlowOpcode::kExecEnd`, absolute address mode |
| 2 | `0x00000000` | Second packed control-flow instruction is NOP |
| 3 | `0x00081000` | `vfetch_full`: source register r0, destination r1, fetch constant vf0 |
| 4 | `0x00060688` | Destination swizzle xyzw; normalized unsigned `k_8_8_8_8` |
| 5 | `0x00000004` | Stride 4 dwords, offset 0 |
| 6 | `0x00081000` | `vfetch_mini`: destination r1 (same register, second fetch result) |
| 7 | `0x40060688` | Destination swizzle xyzw; `is_mini_fetch` bit set; normalized unsigned `k_8_8_8_8` |
| 8 | `0x00000104` | Mini offset 1 dword; stride inherited from `vfetch_full` |

The sequence contains `vfetch_full r1.xyzw, r0.x, vf0` followed by `vfetch_mini r1.xyzw` using the previous full-fetch address and fetch constant. The analyzer must group both attributes under one vertex binding, fetch constant 0, stride 4 dwords. The mini attribute uses offset 1 dword. Both use the unmodified direct vertex-index register `r0.x`.

## Expected analyzer contract

- Shader type: vertex.
- One vertex binding and one active attribute.
- Full-fetch instruction index: 1.
- Mini-fetch instruction index: 2.
- Attribute destination: temporary register r1.
- Index operand: absolute r0.x, unmodified.
- `vertex_fetch_attributes_supported()`: true.
- The translator's opt-in GLES mode emits two `float4` inputs at locations 0 and 1, one for each fetch result.

The fixture intentionally contains no ALU instruction that reads or writes r0.x. The test harness must set fetch constant vf0 to a valid guest-memory range before testing CPU decode or draw submission.
