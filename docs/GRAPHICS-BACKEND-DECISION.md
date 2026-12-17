# Decisão de backend gráfico — R36S / Far Cry 3

Data da auditoria: 2026-12-17

Repositório consumidor: `VUlkanDEVS-IO/FARCRY3-R36S-PORT`
Branch: `feature/arkos-launcher-package`
Base ReXGlue auditada: `barbaruiva25/fc3-nx`
Commit upstream fixado: `fd4f80cce3f96b0114d3977679c3a046ba0fae0f`

## Decisão

**Não substituir Vulkan por OpenGL ES no CMake e não iniciar ainda um backend GLES completo.** Manter o backend Xenos Vulkan original como alvo preferencial, mas tratar sua execução no R36S como experimental até passar os testes de driver, API e apresentação. SDL3 + OpenGL ES 3.2 foi comprovado no aparelho, mas isso só comprova o contexto GLES, não a existência de um renderer Xenos GLES.

DirectX 12 não é um backend nativo viável para ArkOS/Linux. O caminho D3D12 do SDK é condicional a `REXGLUE_USE_D3D12` e não é selecionado para Linux. Uma camada D3D12→Vulkan apenas recolocaria a dependência de Vulkan, sem resolver o driver.

## Evidências no código upstream

### O núcleo Xenos é compartilhado, mas o backend não é

`sdk/src/graphics/CMakeLists.txt` separa:
- núcleo compartilhado: processamento de pacotes, registradores, primitive processor, caches de render target/textura, memória compartilhada e intérprete/tradutor de shader;
- fontes Vulkan: `vulkan/graphics_system.cpp`, `vulkan/command_processor.cpp`, `vulkan/primitive_processor.cpp`, `vulkan/render_target_cache.cpp`, `vulkan/texture_cache.cpp`, `vulkan/shared_memory.cpp`, `vulkan/shader.cpp`;
- tradução SPIR-V: `pipeline/shader/spirv_*.cpp`;
- backend D3D12: conjunto separado de fontes.

O contrato comum `GraphicsSystem` e `CommandProcessor` permite criar um novo backend, mas os objetos concretos de GPU, recursos, pipelines e shaders continuam específicos da API. O tradutor SPIR-V também recebe propriedades/features de `VulkanDevice`. Portanto, GLES exigiria mais do que trocar flags: seria um novo backend, com gerenciamento de recursos, EDRAM/resolves, cache de render targets e texturas, pipelines, sincronização e tradução de shaders para GLSL ES.

### Requisitos Vulkan usados pelo Xenos

O código Vulkan consulta e utiliza recursos como:
- `fragmentStoresAndAtomics` e `vertexPipelineStoresAndAtomics`;
- `VK_KHR_dynamic_rendering` / Vulkan 1.3;
- SPIR-V e pipelines de compute para operações de EDRAM, resolves, conversão e textura;
- extensões/recursos opcionais como shader interlock, sample-rate shading, non-solid fill e outros caminhos condicionais.

A versão máxima solicitada pelo SDK está definida em `sdk/include/rex/ui/vulkan/device.h` como Vulkan 1.3. A compatibilidade do driver não pode ser inferida só por enumerar a GPU: é necessário validar os recursos efetivamente requeridos pelo `VulkanCommandProcessor::SetupContext`, pelo render target cache e pelo tradutor.

### Bloqueio de apresentação

O SDK Linux atual habilita `VK_KHR_xcb_surface` e `VK_KHR_wayland_surface`. `VulkanPresenter` reconhece XCB/Wayland e usa swapchain. O launcher ArkOS inicia em SDL KMSDRM. Não há no código auditado um caminho de superfície Vulkan DRM/KMS/`VK_KHR_display` pronto para esse launcher.

Assim, mesmo que um ICD carregue e crie `VkDevice`, ainda será necessário resolver a apresentação. A proposta de superfície DRM/display precisa ser implementada e testada isoladamente, respeitando o ownership do display para não conflitar com EmulationStation.

## Hardware e ambiente já medidos

- R36S / RK3326 / Mali-G31.
- Kernel ArkOS: `4.4.189`.
- GLIBC do sistema: `2.30`.
- Driver de kernel Mali proprietário/kbase e `/dev/mali0`.
- DRM: `/dev/dri/card0`, `renderD128`.
- SDL3 GLES: contexto ES 3.2 e renderer Mali-G31 inicializaram no teste anterior.
- Loader Vulkan de sistema identificado como `libvulkan.so.1.1.114`.

### MaliSX2 0.7.1

O pacote Linux ARM64 foi transferido para `/tmp/darkzzz-malisx2`, com SHA-256 conferido. O script `--check` identificou a GPU, mas não inicializa uma instância Vulkan. O carregamento da biblioteca falhou com GLIBC 2.32, 2.33 e 2.34 ausentes no sistema GLIBC 2.30.

**Resultado:** MaliSX2 0.7.1 não é utilizável com o loader padrão do ArkOS. Não declarar Vulkan funcional.

## Alternativas e avaliação

### A. Vulkan privado com ICD compatível (prioridade de investigação)

Investigar `JimVulkan/mali-panvk`, que oferece uma variante Linux/GLIBC para Mali sobre kbase, além da variante Android. O README lista G31 como suportada na família Bifrost, mas os dispositivos Bifrost testados explicitamente são G76/G72/G52; G31 não está entre os testes publicados. A variante Linux/GLIBC deve ser compilada com sysroot compatível com GLIBC 2.30, se a base Mesa e as dependências permitirem.

O script `build-glibc.sh` dessa variante configura explicitamente `-Dplatforms=x11,wayland`, com GBM/EGL/GL desabilitados; portanto, o pacote produzido não oferece automaticamente uma superfície KMS/DRM para o SDL KMSDRM do ArkOS. A integração existente de kbase foi reconstruída a partir do tráfego de drivers vendor modernos e não foi validada no kbase do kernel 4.4.189 do R36S. O caminho de build GLIBC é promissor para ABI 2.30, mas exige duas verificações separadas: compatibilidade dos ioctls/UAPI com o kbase antigo e WSI X11/Wayland (ou implementação DRM própria). Não presumir que a versão Linux tem WSI DRM funcional. Também não presumir que qualquer ICD Mesa implementa todos os recursos Vulkan exigidos pelo Xenos.

MaliSX2 pode continuar como experimento separado, mas seu próprio escopo é focado no conjunto Vulkan usado por ARMSX2. A cobertura do renderer Xenos precisa ser comparada antes de qualquer uso.

### Risco adicional do PanVK kbase

O arquivo `src/panfrost/lib/kmod/kbase_kmod.c` do PanVK descreve uma implementação própria do protocolo ioctl kbase, cujas estruturas e semânticas foram recuperadas por observação de um driver vendor. Isso não prova compatibilidade com a ABI kbase antiga do ArkOS. O README do projeto confirma build Linux/GLIBC para ARM64, mas o script limita a plataforma de janela a X11/Wayland. Assim, PanVK é um candidato de pesquisa, não um driver instalável pronto para este R36S.

### B. Backend Xenos OpenGL ES (plano alternativo)

Só iniciar se a trilha Vulkan falhar em um bloqueio irremovível. Reaproveitar o processamento Xenos comum, mas implementar backend GLES separado. Não prometer equivalência de recursos: algumas operações de shader/EDRAM e sincronização Vulkan não têm correspondência direta em GLES 3.2. Será necessário definir uma estratégia de fallback para compute, atomics, interlock, formatos e resolves.

### C. DirectX

D3D12 é Windows-only no SDK e não deve ser alvo de build no ArkOS. Wine/vkd3d não é solução adequada para o RK3326 e não remove a necessidade de Vulkan.

## Plano de testes — gates obrigatórios

1. **Driver/ABI:** compilar ou obter ICD ARM64 que carregue com GLIBC 2.30, sem substituir bibliotecas globais; validar especificamente os ioctls kbase do kernel 4.4.189.
2. **Loader:** validar loader Vulkan compatível com a versão de API e o ICD em diretório privado.
3. **Probe Vulkan:** executar `vkCreateInstance`, enumerar extensões, GPU física, propriedades, features, `vkCreateDevice` e fila gráfica/compute.
4. **Cobertura Xenos:** confrontar features e extensões retornadas com as verificações do Xenos Vulkan (compute, storage atomics, formatos, sample-rate, interlock, dynamic rendering etc.). Falha em requisito obrigatório encerra a trilha daquele ICD.
5. **WSI:** provar uma superfície/swapchain no modo de vídeo real do ArkOS. O PanVK GLIBC atual configura X11/Wayland, não KMSDRM; se necessário, desenvolver/validar WSI DRM ou uma ponte de janela leve. O teste deve confirmar aquisição, apresentação e restauração da tela. Não iniciar jogo durante este gate.
6. **Smoke test gráfico:** executar teste Vulkan simples de clear/triângulo fullscreen 640x480 em processo isolado.
7. **Integração:** só então alterar o SDK para uma superfície DRM/display ou outro caminho de janela validado.
8. **Runtime Far Cry 3:** depois dos gates gráficos, continuar os bloqueios independentes de codegen, dados do usuário, boot, threads e gameplay.

## Regras de segurança para o launcher DARKZzz

- Nenhuma alteração em `/lib`, `/usr/lib`, symlinks globais, kernel ou pacotes do ArkOS.
- Driver e loader de teste em diretório exclusivo de `/tmp`, com SHA-256 fixo e validação de arquivo.
- Variáveis de ambiente limitadas ao processo do jogo.
- Limpar arquivos temporários com `trap` após encerrar o processo.
- Não remover caches persistentes úteis (shaders/saves).
- Não iniciar fallback automático Vulkan→GLES sem backend GLES Xenos real.
- Em caso de falha, registrar etapa, código Vulkan e log em diretório persistente pequeno.

## Estado

Esta auditoria é uma decisão de arquitetura/documentação, não uma implementação do backend e não uma build jogável. O próximo artefato de engenharia deve ser um probe Vulkan mínimo para o R36S e uma avaliação de build do PanVK kbase com GLIBC 2.30. Nenhum backend deve ser declarado funcional antes dos gates acima.


## Update 2026-12-17 — SDL3 KMSDRM Vulkan WSI

### New positive finding: SDL3 already implements KMSDRM Vulkan surfaces

SDL3's KMSDRM backend has a Vulkan path in `src/video/kmsdrm/SDL_kmsdrmvulkan.c`. It requires `VK_KHR_surface` and `VK_KHR_display`, enumerates the connected display and modes, selects a mode matching the SDL window dimensions, and calls `vkCreateDisplayPlaneSurfaceKHR`. Therefore, we do not need to invent the SDL/KMSDRM Vulkan integration from scratch. The intended path is SDL3 Vulkan + KMSDRM, with a 640x480 SDL window, if the ICD exposes working display WSI.

### Important limitation discovered in PanVK kbase

The current `JimVulkan/mali-panvk` source initializes PanVK WSI using:

```c
wsi_device_init(..., -1, ...)
```

and the generic `wsi_display_init_wsi` treats a negative DRM display fd as no display. That means the existence of `VK_KHR_display` in generic Mesa code does not prove the kbase ICD will enumerate a display for SDL KMSDRM. The current PanVK GLIBC README only documents X11/Wayland presentation, not direct KMSDRM.

The R36S exposes a separate display-controller DRM node `/dev/dri/card0` while the Mali GPU itself is accessed through `/dev/mali0`. A possible targeted PanVK WSI patch is to open a configurable display node (default candidate `/dev/dri/card0`), acquire DRM master where possible, and pass that fd to `wsi_device_init`. This must be treated as experimental: it may conflict with SDL's own DRM master handling, and the display controller's format/modifier/plane capabilities must be checked. Do not merge or install this patch until the WSI probe proves the device behavior.

### Probe additions

- `tools/vulkan-probe/vulkan_probe.c` reports Vulkan 1.2/1.3 features and Xenos-specific feature/extension flags.
- `tools/vulkan-probe/sdl_kmsdrm_vulkan_probe.c` uses the installed SDL3 dynamically, requests a 640x480 Vulkan window, and checks surface creation, present-queue support, capabilities, formats and modes. It does not yet submit/present a swapchain image.
- The build workflow produces both ARM64 executables against Debian Buster (GLIBC 2.28), with an enforced symbol ceiling no newer than GLIBC 2.28.

### Next validation sequence

1. Finish the CI build and obtain both probe binaries.
2. Run the non-display Vulkan probe on the R36S first. It must enumerate Mali-G31 and create a logical device before any WSI attempt.
3. Inspect the kernel kbase UAPI version/driver metadata using read-only sysfs queries; do not issue speculative allocation or context-creation ioctls.
4. Run the SDL3 KMSDRM surface probe only while EmulationStation is stopped, with an automatic restart even on failure.
5. If the current PanVK reports no display/surface, prototype the isolated `/dev/dri/card0` WSI-fd patch in a separate branch. Do not replace the stock Vulkan loader or Mali libraries.
6. Only after surface and queue support pass, add swapchain creation and a single 640x480 test frame.

### Current status

The first standalone Vulkan probe build completed successfully with a maximum GLIBC symbol requirement of `GLIBC_2.17`. This proves the probe's ABI is suitable for the ArkOS GLIBC 2.30 baseline; it does not prove a Vulkan ICD works. The updated build including the SDL3 KMSDRM probe is still being validated by Actions. No Vulkan driver has yet been loaded successfully on the R36S, and no Vulkan frame has been presented.


### PanVK CI toolchain correction

The first cross-build attempts exposed build-host prerequisites rather than R36S incompatibilities: LLVM/SPIR-V translator packages must use the same major version, Mesa 27 requires Meson >= 1.4, and the Debian Buster ARM64 sysroot must be extracted as foreign-architecture packages rather than executed under QEMU. The CI workflow now aligns LLVM 20 + SPIR-V Translator 20, installs Meson >= 1.4 in an isolated Python virtual environment, and assembles a Buster ARM64 sysroot without emulating the target userspace.


## PanVK kbase ABI handshake audit

The current PanVK `src/panfrost/lib/kmod/kbase_kmod.c` does not infer compatibility from the GPU name alone. It first attempts the CSF version-check ioctl using UAPI `1.21`, then falls back to the Job Manager version-check ioctl using `11.31`. After a successful fresh-context handshake it performs `SET_FLAGS`, maps a tracking page and queries GPU properties. The source comments identify `11.31` as the reference DDK handshake for its JM path.

The R36S is running kernel `4.4.189` and exposes a Mali-G31 Job Manager-era driver, but the actual kbase UAPI version has not yet been confirmed. A successful `gpuinfo` sysfs read only identifies the GPU; it does not prove the version-check ioctl or memory-management UAPI is compatible.

The first hardware run must therefore be limited to the standalone Vulkan probe and the ICD's normal device enumeration/device creation. Do not manually issue speculative kbase allocation ioctls. If PanVK fails at `VERSION_CHECK`, `GET_GPUPROPS`, or context initialization, preserve the exact errno/log and stop; do not keep retrying different guessed UAPI versions on the live kernel.


## R36S baseline Vulkan probe result

The first ARM64 probe was transferred to `/tmp/darkzzz-vulkan-probes` and executed without stopping EmulationStation.

Observed:
- `getconf GNU_LIBC_VERSION`: glibc 2.30.
- Kernel: 4.4.189.
- Loader-reported API: 1.1.0.
- Instance extensions reported: 2; none of `VK_KHR_surface`, `VK_KHR_display`, XCB, Wayland or properties2 were available.
- `vkCreateInstance`: `-9` (`VK_ERROR_INCOMPATIBLE_DRIVER`).
- EmulationStation remained running.

Interpretation: the stock Vulkan loader has no usable ICD configured/available in this ArkOS image. This result does not show that the Mali GPU is incapable of Vulkan; it shows the current loader cannot create an instance without a compatible ICD. It also confirms a Vulkan 1.3 private loader is likely required because the stock loader reports only Vulkan API 1.1.0, below the Xenos SDK's 1.3 requirement.

The two probe binaries were transferred and executed from `/tmp`; no system files or EmulationStation processes were changed. Next: finish the PanVK ARM64 GLIBC build, bundle a private Vulkan 1.3 loader built against the same old sysroot, and then repeat the probe with `VK_ICD_FILENAMES` pointing at the private ICD manifest.


### Additional KMS presentation requirement: DRM atomic modesetting

The Mesa KHR_display WSI implementation used by PanVK does not stop at display enumeration. Its swapchain presentation path performs DRM atomic property updates and calls `drmModeAtomicCommit`; it also reacquires/releases DRM master as needed. Therefore, a successful Vulkan display surface query is only an intermediate gate. The R36S Rockchip DRM node `/dev/dri/card0` must expose working atomic modesetting, connector/CRTC/plane properties and a compatible scanout format/modifier.

The ArkOS kernel is `4.4.189`; atomic support in this vendor kernel has not yet been verified. The final 640x480 gate must create a swapchain, acquire an image, submit a clear, present it through DRM atomic commit, and restore EmulationStation. If the kernel's DRM driver lacks atomic support or the required plane properties, a direct PanVK KHR_display path will need a different KMS bridge or GLES fallback.


### Private loader cross-link correction

The first private Vulkan loader cross-build produced a valid AArch64 `libvulkan.so.1.3.290`, but its GLIBC symbol ceiling was `GLIBC_2.38`, so it was correctly rejected for ArkOS. The cause is the host AArch64 GCC runtime being pulled into the shared library. The cross-build now requests static libgcc to avoid importing the host runtime; the next CI run must still pass the explicit GLIBC <= 2.28 check before the loader is accepted.


### PanVK upstream release pin and GLIBC compatibility

The upstream PanVK r11 release (v1.7.0, 2026-12-16) includes a Linux/GLIBC ARM64 package and lists Mali-G31 in its Bifrost support table, but its published Linux build guidance uses a Debian 11 GLIBC 2.31 root filesystem. The R36S has GLIBC 2.30, so the prebuilt release is not assumed compatible. The CI source build is pinned to release commit `f43437501d8cd8c0733327adaf87d818d86ce64b` and cross-built against an older GLIBC 2.28 sysroot; any binary is accepted only if its actual ELF GLIBC symbol ceiling is <= 2.28.


### Private loader build passed

CI run `50132768601` built the AArch64 Vulkan Loader v1.3.290 successfully. ELF verification confirms:
- ELF64 AArch64.
- SONAME `libvulkan.so.1`.
- `DT_NEEDED`: `libdl.so.2`, `libpthread.so.0`, `libm.so.6`, `libc.so.6`, `ld-linux-aarch64.so.1`.
- Highest imported GLIBC symbol version: `GLIBC_2.17`.

This loader is ABI-compatible with the R36S GLIBC 2.30 and is packaged as a temporary runtime component. The next hardware test verifies that it reports Vulkan 1.3 on the device; no ICD is bundled in this loader-only artifact.
