# R36S GLES shader-porting plan

Status: standalone SPIR-V -> GLSL ES 3.20 translator exists; physical Mali-G31 EGL/GLES 3.2 capabilities have been measured. No game shader has been compiled yet.

## 1. Keep the upstream Xenos translator

The Xenos microcode decoder and `SpirvShaderTranslator` in the pinned `fc3-nx` submodule remain the source of truth. Do not create a second Xenos ISA decoder or hand-write per-game shaders.

Planned pipeline:

1. Xenos shader microcode -> upstream `SpirvShaderTranslator` SPIR-V.
2. Validate/reflect the generated SPIR-V and inspect its required capabilities/resources.
3. Cross-compile SPIR-V -> GLSL ES 3.20 with Khronos SPIRV-Cross.
4. Apply explicit GLES binding remaps for UBOs, SSBOs, samplers and textures.
5. Compile/link through GLES; preserve shader/program logs and reflection metadata.
6. Reject unsupported capabilities before draw submission.

SPIRV-Cross officially supports GLSL ES output through `CompilerGLSL::Options` (`version=310`, `es=true` in its example; this project targets 320). Its README recommends static linking for the C++ API because that API is not ABI-stable. References:
- https://github.com/KhronosGroup/SPIRV-Cross
- https://registry.khronos.org/OpenGL/specs/es/3.2/GLSL_ES_Specification_3.20.html

## 2. What the upstream SPIR-V translator already emits

The pinned upstream translator creates:
- UBOs for system constants, float constants, bool/loop constants and fetch constants.
- A shared-memory storage buffer `XeSharedMemory` containing uint32 words.
- A separate EDRAM storage buffer.
- Texture and sampler resources with descriptor-set/binding decorations.
- Optional memory-export writes and atomic operations.
- Optional fragment shader sample interlock, demote-to-helper-invocation, sample-rate shading and other capability-dependent code.

The shared-memory translator may split the 512 MiB guest physical address space into multiple storage-buffer bindings when the device's maximum storage-buffer range is smaller than 512 MiB. The shader performs address-to-binding selection itself. This is why a simple UBO/attribute rewrite is not sufficient.

The upstream `SpirvShaderTranslator::Features` currently derives several capabilities from Vulkan properties. A GLES profile must be constructed from actual GLES limits/extensions; it must not reuse Vulkan feature booleans.

## 3. GLES 3.2 compatibility gates

GLES 3.2 provides shader storage blocks, but this does not mean every Vulkan SPIR-V feature is legal or efficient on the R36S.

At runtime query and log at least:
- `GL_VERSION`, `GL_RENDERER`, `GL_VENDOR`, `GL_SHADING_LANGUAGE_VERSION`.
- `GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS`, `GL_MAX_SHADER_STORAGE_BLOCK_SIZE`, `GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS`.
- `GL_MAX_UNIFORM_BUFFER_BINDINGS`, `GL_MAX_UNIFORM_BLOCK_SIZE`.
- Vertex/fragment texture-unit limits, image-unit limits where exposed, draw-buffer limits and vertex-attribute limits.
- The full extension string, especially any extension required for fragment shader interlock, demote/helper invocation, sample shading, sparse buffers or advanced atomics.

Do not infer support from the GLES version string alone. In particular, the existing Vulkan translator may request:
- fragment shader sample interlock for Xenos EDRAM output-merger semantics;
- shader demote-to-helper-invocation;
- vertex/fragment storage writes and atomics for memexport;
- tessellation/domain shader variants;
- sample-rate shading.

Each optional feature needs a GLES capability gate and a tested fallback. If no semantically correct fallback exists, fail the draw with a diagnostic rather than silently outputting incorrect pixels.

## 4. Shared-memory strategy for 1 GiB R36S

Do not allocate a fixed 512 MiB GL buffer by default. The R36S has limited physical memory and the game/runtime also need memory for code, textures, render targets, audio and the OS.

The initial `GlesSharedMemory` implementation is deliberately CPU-only: it preserves upstream page invalidation/watch behavior while consumers stage only the ranges they need. The index adapter already streams guest DMA index ranges into a reusable EBO.

Proposed next GPU-read path:
1. For each draw, gather the guest ranges referenced by active vertex-fetch constants and any other read-only fetches.
2. Build a compact per-draw/per-frame SSBO containing only those pages.
3. Maintain a page-table mapping from guest physical page number to compact SSBO page slot; unmapped pages read as zero.
4. Modify the GLES shader path's shared-memory load helper to translate guest byte addresses through that page table.
5. Keep page mappings stable for the lifetime of submitted draws and invalidate/re-upload only changed pages.
6. Add explicit handling for guest writes/memexport later; read-only vertex fetch is the first milestone.

This page-table design is a proposal, not implemented. It must be benchmarked for shader instruction cost, upload bandwidth and memory use before becoming the default.

## 5. Milestone order

### S1 — offline translation harness
- Add SPIRV-Cross as a pinned, reproducible dependency (static C++ API or stable C API).
- Feed synthetic vertex/fragment SPIR-V into the translator and produce GLSL ES 3.20.
- Reflect descriptor sets, bindings, stage inputs/outputs and required capabilities.
- Run GLSL compilation in a real GLES 3.2 context on the R36S before connecting it to game draws.

### S2 — simple vertex shader path
- Start with vertex shaders that use only system/fetch constants and read-only guest vertex fetch.
- Implement compact shared-memory staging/page mapping.
- Verify endian, format unpacking, bounds behavior and out-of-range zero reads against the upstream translator.
- Connect the generated program to the existing `GlesPrimitiveProcessor` and `DrawBridge`.

### S3 — textures and ordinary fragment shaders
- Port texture/sampler reflection and cache bindings.
- Implement supported render-target outputs and basic depth/blend state.
- Keep EDRAM output-merger differences explicit; do not assume GLES framebuffer blending is equivalent to Xenos.

### S4 — advanced Xenos behavior
- Fragment interlock/EDRAM, MSAA, depth/stencil corner cases.
- Memexport and atomic writes with readback/coherency.
- Tessellation and point/rectangle shader variants.
- Shader cache persistence and invalidation.

## 6. Acceptance criteria

A shader path is considered implemented only when:
- the exact generated SPIR-V passes validation;
- SPIRV-Cross emits valid GLSL ES 3.20;
- the R36S GLES driver compiles and links it;
- resource bindings and limits are logged and checked;
- at least one real game shader using that feature produces a verified draw;
- unsupported features fail closed with a useful log.

No XEX, game microcode, extracted assets or proprietary generated shader data should be committed to the repository.

## 7. First translator implementation

The repository now has a first `GlesShaderTranslator` wrapper:
- SPIRV-Cross is fetched at immutable commit `f11ba9f0b21ba8fc15153d50a2a1ae31ab1cf8f7` (release tag `vulkan-sdk-1.4.363.0`) and statically builds only `spirv-cross-core` and `spirv-cross-glsl`.
- GLSL ES 3.20 is selected explicitly; Vulkan descriptor-set decorations are removed and UBO, SSBO, storage-image and sampled-image bindings are remapped into independent GLES binding namespaces.
- Separate image/sampler pairs are combined for GLES. Required extensions are returned and checked against the caller's actual device extension list.
- SPIR-V stage is checked against the requested entry point. Unsupported resource classes (atomic counters, subpass inputs, acceleration structures, tensors and shader-record buffers) fail closed.
- Clip-space depth correction and Y flip are explicit options.

Host CTest fixtures currently verify:
- vertex SPIR-V with UBO at set 1/binding 0 -> GLSL ES 3.20 with GL UBO binding 0;
- fragment SPIR-V with separate image and sampler -> one combined GLSL ES sampler and texture-unit binding 0.

The host regression workflow passed run #50 on commit `3e153b6d81a5cc10fb933840b7b6c008f576d961`. These are synthetic shader fixtures; this does not yet prove the upstream Xenos shader output compiles on the Mali driver or that a game draw works.

## 8. Next shader tasks

1. Query and log real GLES 3.2 limits/extensions from the R36S and construct `GlesShaderLimits` from those values.
2. Feed actual SPIR-V emitted by the upstream Xenos translator (from a legally owned local game image) into this wrapper without committing proprietary shader data.
3. Verify required extensions and descriptor remaps for real vertex and pixel shaders.
4. Compile/link generated GLSL on the physical Mali-G31 GLES context and preserve shader/program logs.
5. Connect the translator to the upstream `Shader` cache and the future GLES CommandProcessor; the wrapper is currently standalone.


## 9. Physical Mali-G31 capability results (26/12/2026)

The R36S was queried with an ARM64 GBM/EGL pbuffer probe; it returned `EGL_GLES_CONTEXT_OK` and GL error 0. Active driver: ARM Bifrost r13p0-01rel0, renderer Mali-G31, OpenGL ES 3.2 / GLSL ES 3.20.

Measured limits: SSBO bindings 70; combined shader storage blocks 35; max block size 256 MiB; **vertex shader storage blocks 0**; fragment shader storage blocks 35. UBO bindings 72; max uniform block 16 KiB. Texture units 16 vertex, 16 fragment, 96 combined. Image units 8 total (0 vertex, 8 fragment). Vertex attributes 16; draw buffers/color attachments 4; max samples 16.

The driver exposes `GL_EXT_shader_pixel_local_storage`, `GL_ARM_shader_framebuffer_fetch`, `GL_OES_shader_image_atomic`, and `GL_EXT_draw_elements_base_vertex`. These are candidates for investigation, not proven replacements for Xenos EDRAM/interlock semantics.

`GlesShaderLimits` now includes stage-specific SSBO limits. Vertex translation uses the measured zero limit; fragment translation uses 35. Vertex shaders requiring the upstream shared-memory SSBO helper must be routed through a vertex-stage-compatible fetch implementation (for example selective CPU staging into GLES attributes) before they can run. No real Xenos game shader has been compiled or drawn yet.


## 10. Selective vertex fetch without vertex-stage SSBO

The physical Mali-G31 probe reports GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS = 0; the GLES backend must not expose upstream XeSharedMemory SSBO loads to vertex shaders on this target.

The first CPU-staged implementation is GlesVertexFetch:
- consumes upstream Shader::VertexBinding metadata and the matching RegisterFile vertex fetch constant;
- requires an explicit Xenos-result-register -> GLES vertex-input-location map from the shader rewrite/reflection stage; it never assumes that a guest temporary register number is itself a GL attribute location;
- validates that the constant is a vertex fetch and checks the exact byte span against both the fetch-constant size and the 512 MiB guest physical shared-memory limit;
- copies only the caller-selected [min_vertex, min_vertex + vertex_count) span, bounded by the maximum byte extent of active attributes;
- applies the Xenos fetch endian transform to the staged dwords;
- creates a per-binding GL_STREAM_DRAW VBO and binds parsed attributes with glVertexAttribPointer / glVertexAttribIPointer;
- releases all per-frame VBOs in EndFrame; it never mirrors the full guest memory in GPU storage.

Supported initial direct GLES attribute formats: 8_8_8_8, 2_10_10_10, 16_16, 16_16_16_16, 16-bit float pairs/quads, 32-bit scalar/pairs/quads and 32-bit float scalar/pairs/triples/quads. Formats requiring Xenos-specific shader unpacking (10_11_11, 11_11_10), exponent adjustment, negative attribute offsets and non-register destinations fail closed.

The upload API requires the caller to provide a conservative vertex index range. It returns a compact stream and base_vertex = -min_vertex for indexed draw integration. This is only the stream-upload stage: the eventual command processor must derive min/max from the processed index data, preserve the guest-visible vertex index used by shader r0/index-dependent fetches, bind the correct VAO, and select glDrawElementsBaseVertex only after validating the extension and its semantics. Until that integration exists, do not describe the backend as rendering real draws.

## 11. EDRAM extension assessment on the measured Mali-G31

The physical probe reports both GL_EXT_shader_pixel_local_storage and GL_ARM_shader_framebuffer_fetch. A capability query module now records extension presence and the PLS storage limits / framebuffer-fetch MRT capability from the active context.

### Pixel Local Storage

PLS is a plausible on-chip scratch store for some per-pixel intermediate state. The extension guarantees persistence across fragment shader invocations covering the same pixel, but its contents become undefined if commands that flush the GL command stream are issued while PLS is enabled. PLS is not an arbitrary addressable 10 MiB Xenos EDRAM heap: it is per-pixel storage, has format/layout constraints, no API backing store, and the base EXT version does not permit a shader to write both PLS and ordinary user fragment outputs in the same invocation. The Mali extension list did not report GL_EXT_shader_pixel_local_storage2, so do not assume the PLS2 relaxations.

Potential use: a dedicated render pass could hold a compact per-pixel blend/depth metadata representation and later resolve it to a normal attachment, if all draws and synchronization stay within the PLS lifetime. This still needs explicit handling for Xenos tile addressing, circular EDRAM ranges, multisample/sample ordering, depth/stencil, multiple render targets, format conversion and resolve operations. It is not yet a valid general EDRAM implementation.

### ARM Framebuffer Fetch

GL_ARM_shader_framebuffer_fetch exposes gl_LastFragColorARM for color attachment 0. The spec restricts meaningful reads to unsigned-normalized fixed-point color formats; with multisampling, the value may be an implementation-dependent combination of covered samples unless per-sample fetch is enabled. Multiple color attachments require the implementation's FRAGMENT_SHADER_FRAMEBUFFER_FETCH_MRT_ARM capability query to be true. The related depth/stencil extension is absent from the physical probe.

Potential use: programmable color blending for a narrow single-sample UNORM color-target path, and possibly MRT only if the queried capability says so. It does not expose arbitrary EDRAM addresses, Xenos tile layout, all four color targets, 64-bit formats, depth/stencil, or exact per-sample data by default.

### Decision

Neither extension is a replacement for fragment shader interlock or a drop-in EDRAM backend. The current code only queries and classifies capabilities; it does not generate PLS/framebuffer-fetch shaders or enable those paths. Keep the full EDRAM output merger unsupported until a format/sample/depth/stencil/addressing compatibility matrix is implemented and tested against known Xenos behavior.

References:
- Khronos EXT_shader_pixel_local_storage specification: https://registry.khronos.org/OpenGL/extensions/EXT/EXT_shader_pixel_local_storage.txt
- Khronos ARM_shader_framebuffer_fetch specification: https://registry.khronos.org/OpenGL/extensions/ARM/ARM_shader_framebuffer_fetch.txt
- ARM Mali OpenGL ES 3.x Developer Guide, Pixel Local Storage: https://developer.arm.com/-/media/developer/Graphics%20and%20Multimedia/Developer%20Guides%20-%20PDFs/arm_mali_gpu_opengl_es_3-x_developer_guide_en.pdf


## 12. Implementation notes — first selective fetch adapter

The branch now contains the first source implementation in platform/r36s/gles/vertex_fetch.{h,cpp} and platform/r36s/gles/primitive_processor.{h,cpp}:
- GlesPrimitiveProcessor retains the small builtin index staging table and exposes GetVertexIndexRange(). It scans the already-processed host index stream (guest DMA or host-converted) while skipping the fixed primitive-restart value, and includes VGT_INDX_OFFSET in the effective vertex-index bounds. Auto-indexed draws use the register offset plus draw count.
- The caller must call GetVertexIndexRange before Resolve uploads and frees the converted-index staging copy, then pass min/max to GlesVertexFetch::Upload. kHostBuiltinForDMA is rejected because its adapter indices are not yet the actual guest vertex IDs.
- GlesVertexFetch checks fetch constant type, address/size bounds, stride and active attribute extents; it performs endian conversion on staged dwords and creates one compact VBO per upstream vertex binding. It currently handles a conservative subset of direct attribute formats and rejects shader-side conversion cases.
- The returned base_vertex is VGT_INDX_OFFSET - min_effective_vertex for indexed draw integration, and guest_vertex_index_bias is min_effective_vertex. The eventual shader translation must add that bias back to the GLES vertex ID so Xenos r0 and indexed/dynamic fetches observe the original guest index. The future command processor must also bind the correct VAO and select glDrawElementsBaseVertex only after validating the extension and its semantics. No production draw is connected yet.
- GlesEdramCapabilities queries PLS storage sizes, ARM framebuffer-fetch MRT capability and extension presence. It classifies candidates only; it does not enable those features or claim EDRAM compatibility.

The capability probe was extended to print PLS size limits and ARM framebuffer-fetch MRT support. The ARM64 probe artifact built successfully (workflow run #7, artifact SHA-256 00d479639cb49fdc542e13432cac4a51b9ee2e384be592375acfe27f5e45263d). Physical execution of this extended probe is pending review approval for the read-only Paramiko transfer/run.
