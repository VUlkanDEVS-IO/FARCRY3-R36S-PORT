# Third-party notices

## Khronos SPIRV-Cross

- Project: https://github.com/KhronosGroup/SPIRV-Cross
- Version tag: `vulkan-sdk-1.4.363.0`
- Pinned commit: `f11ba9f0b21ba8fc15153d50a2a1ae31ab1cf8f7`
- Usage: statically built `spirv-cross-core` and `spirv-cross-glsl` libraries for translating upstream Xenos SPIR-V into GLSL ES 3.20.
- License: dual-licensed under Apache License 2.0 or MIT. The exact license texts are available in the upstream repository's `LICENSE` and `LICENSES/` directory.

The dependency is fetched at configure time with CMake FetchContent; its source is not copied into this repository. Preserve this notice and the upstream license terms when distributing binaries that include SPIRV-Cross.
