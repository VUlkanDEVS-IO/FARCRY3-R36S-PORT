# Xenos vertex-fetch fixture: direct r0.x

This is a six-dword, little-endian Xenos vertex-shader microcode fixture. It is a minimal parser/translation contract fixture, not a game shader and not GLSL/SPIR-V source.

## Instruction layout

| Dword | Value | Meaning |
|---:|---:|---|
| 0 | `0x00011001` | Control-flow `exece`: execute one instruction at dword address 1; fetch sequence bit set |
| 1 | `0x00002800` | `ControlFlowOpcode::kExecEnd`, absolute address mode |
| 2 | `0x00000000` | Second packed control-flow instruction is NOP |
| 3 | `0x00081000` | `vfetch_full`: source register r0, destination r1, fetch constant vf0 |
| 4 | `0x00060688` | Destination swizzle xyzw; normalized unsigned `k_8_8_8_8` |
| 5 | `0x00000004` | Stride 4 dwords, offset 0 |

The active fetch is `vfetch_full r1.xyzw, r0.x, vf0`. It has one active vertex binding, fetch constant 0, stride 4 dwords, format `8_8_8_8`, and uses the unmodified direct vertex-index register `r0.x`.

## Expected analyzer contract

- Shader type: vertex.
- One vertex binding and one active attribute.
- Attribute instruction address: instruction 1.
- Attribute destination: temporary register r1.
- Index operand: absolute r0.x, unmodified.
- `vertex_fetch_attributes_supported()`: true.
- The translator's opt-in GLES mode emits one `float4` input at location 0 for this instruction.

The fixture intentionally contains no ALU instruction that reads or writes r0.x. The test harness must set fetch constant vf0 to a valid guest-memory range before testing CPU decode or draw submission.
