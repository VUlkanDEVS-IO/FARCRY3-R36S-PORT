# FARCRY3-R36S-PORT — baseline técnico consolidado
Data da consolidação: 2026-12-25

## 1. Estado executivo

O projeto é uma adaptação experimental de Far Cry 3 (Xbox 360) para Linux AArch64 no R36S/ArkOS, usando a recompilação estática PowerPC→C++ do fc3-nx/ReXGlue. **Não existe ainda runtime completo nem build jogável para o R36S.** Os testes CI existentes demonstram cross-compilation, testes CPU e integração parcial; não equivalem a execução física do jogo.

Objetivo final: executar como port nativo do ArkOS/EmulationStation, com launcher em `/roms/ports/`, sem substituir o sistema operacional e sem exigir remoção do microSD.

## 2. Repositório e referências Git

- Repositório: https://github.com/VUlkanDEVS-IO/FARCRY3-R36S-PORT
- Branch padrão: `main`
- HEAD de `main` nesta auditoria: `5a67ffd79bbe06375bf4689d158e62d0e74713dc` (18/12/2026).
- Submódulo: `upstream/fc3-nx`
- Commit upstream fixado: `fd4f80cce3f96b0114d3977679c3a046ba0fae0f`.
- Branches encontradas:
  - `main`: `5a67ffd79bbe06375bf4689d158e62d0e74713dc`.
  - `r36s/gles-backend-architecture`: `92f0d6e60c091dd1e56bbeb9746b130f31b3749c`; é descendente de main (8 commits à frente, 0 atrás) e contém a documentação/ponte inicial GLES. **É a melhor base técnica atual para continuar o backend**, sem afirmar que já seja o port completo.
  - `r36s/bring-up`: `18e8fb6b57face911b0532304a6bb8cdd31de258`; divergiu de main (9 à frente e 9 atrás), com probe SDL3 adicional.
  - `feature/arkos-launcher-package`: `9f3aa6342afc74a80255791cf3812e7e9fa9a18a`; divergiu de main (91 à frente e 5 atrás). Contém launcher/config de ArkOS, probes Vulkan/KMS, experimentos PanVK/MaliSX2 e documentação de ABI. Não fazer merge cego: revisar e selecionar commits/arquivos porque há divergência e experimentos com pressupostos antigos.
- Regra: não apagar branches nem mover refs/force-push. Fazer integração por revisão/merge seletivo e preservar histórico.

## 3. Estrutura comprovada em main

- `.github/workflows/`: probes ARM64, runtime graphics, triângulo GLES e teste PM4→GLES.
- `cmake/r36s-linux-aarch64.cmake`: toolchain Linux AArch64/Cortex-A35.
- `docs/DEVICE-PROBE.md`, `docs/R36S-PORTING-PLAN.md`, `docs/UPSTREAM-BASE.md`.
- `platform/r36s/r36s_probe.cpp`: diagnóstico de CPU/RAM/DRM/SDL3/Vulkan.
- `platform/r36s/sdl3_gl_probe.cpp`: probe SDL3/GL.
- `platform/r36s/gles_triangle_fps.cpp`: teste de apresentação GLES.
- `platform/r36s/pm4_gles_translation_test.cpp`: teste CPU de mapeamento PM4 DRAW_INDX_2 para topologias GLES; não é renderer de produção.
- A branch GLES acrescenta `platform/r36s/gles/draw_bridge.{h,cpp}` e CMake. A ponte consome o `PrimitiveProcessor` upstream e emite draw calls GLES para topologias suportadas, mas ainda não implementa uma classe completa `CommandProcessor::IssueDraw`, provider real de índices, vertex fetch, shaders, recursos nem registro do backend.

## 4. Hardware e ambiente do R36S — leitura SSH real em 25/12/2026

Conexão read-only via Paramiko 5.1.0 a partir do PC foi estabelecida com sucesso. Dados retornados pelo aparelho:

- Kernel: Linux `4.4.189`, AArch64.
- Identificação reportada: `GameConsole R36S Soy Sauce Panel 5`.
- RAM: 918 MiB total, 144 MiB usados, 548 MiB livres, 751 MiB disponíveis; swap 1 GiB.
- GLIBC: `2.30`.
- Armazenamento: raiz 11 GiB com 2.8 GiB livres; `/roms` 19 GiB com 1.6 GiB livres (92% ocupado).
- Nós: `/dev/mali0`, `/dev/dri/card0`, `/dev/dri/renderD128`, `/dev/fb0`; dispositivos de input `event0..event4`.
- Usuário de execução `ark` está nos grupos `video` e `input`.
- Bibliotecas: SDL2 2.0.10, SDL3 (`libSDL3.so.0.4.16`), EGL, GLESv2; também foram encontrados userspace Mali proprietário Bifrost G31 e `panfrost_dri.so`.
- O EGL/GLES do sistema resolve para `libmali-bifrost-g31-rxp0-wayland-gbm.so`; existe também variante `...rxp0-gbm.so` em `/usr/local/lib`.
- Vulkan: `libvulkan.so.1.1.114` está instalado, mas `/etc/vulkan/icd.d` estava vazio e não foi encontrado manifest ICD funcional. A presença do loader NÃO prova que exista dispositivo Vulkan utilizável.
- `/usr/share/glvnd/egl_vendor.d/50_mesa.json` é configuração de vendor EGL, não um ICD Vulkan.
- O teste de inventário atual não executou `vkCreateInstance`, `vkEnumeratePhysicalDevices`, criação de device, superfície ou swapchain. Vulkan permanece não validado.
- Histórico documentado na branch de arquitetura: SDL3 criou contexto OpenGL ES 3.2 com renderer Mali-G31 e apresentou triângulo 640×480 em teste anterior. Isso comprova apenas o caminho básico SDL3/GLES naquele teste, não o renderer Xenos. Repetir o teste usando o estado atual e guardar log.

## 5. Decisão de arquitetura gráfica

Não trocar Vulkan por GLES por uma simples flag, nem declarar qualquer backend funcional por causa de bibliotecas presentes.

Trilha Vulkan:
1. Usar probe ARM64 isolado para identificar loader/ICD, API, GPU, extensões/features, filas e criação de device.
2. Confirmar a superfície KMSDRM/DRM e swapchain/present no modo real do ArkOS. O presenter upstream documentado cobre XCB/Wayland; launcher ArkOS usa SDL KMSDRM, portanto WSI é um bloqueio separado.
3. Conferir recursos obrigatórios do Xenos Vulkan (incluindo Vulkan 1.3/dynamic rendering, storage atomics e requisitos de compute/shader) contra o ICD real.
4. A branch `feature/arkos-launcher-package` documenta MaliSX2 0.7.1, PanVK/kbase e probes privados. O teste anterior do MaliSX2 falhou com dependência GLIBC 2.32+ no sistema GLIBC 2.30; há investigação de loader privado `/opt/glibc-2.42`, mas não assumir que funcione. PanVK para kbase é experimental e a WSI documentada era X11/Wayland, não KMSDRM pronto.
5. Não instalar drivers, alterar /lib ou /usr/lib, symlinks globais, kernel, nem configuração persistente do ArkOS para experimentar.

Trilha GLES:
- É um backend alternativo de engenharia, não um fallback automático.
- Preservar parser/dispatcher PM4 e `PrimitiveProcessor` originais; implementar o renderer concreto e `IssueDraw`, sem duplicar parser.
- Faltam vertex/index fetch com validação de memória guest, estado Xenos→GLES, shader microcode Xenos→GLSL ES 3.20, texturas/samplers, tiled formats, eDRAM/render targets/FBO/resolves/MSAA, sincronização, cache e lifecycle de recursos.
- GLES 3.2 não substitui automaticamente compute, atomics, interlock e outras operações do renderer Vulkan. Definir equivalências/fallbacks explicitamente.

**Próxima decisão deve vir do probe Vulkan físico e do teste KMSDRM; depois comparar custo/risco com continuar o backend GLES já iniciado.** Não declarar vitória antecipada de nenhuma trilha.

## 6. Runtime, boot e codegen

- O upstream é um port para Nintendo Switch/PC, não um port Linux ARM64 pronto.
- O SDK tem caminho Linux ARM64, mas a adaptação requer Clang 18+ conforme auditoria da branch de adaptação; toolchain GCC simples não é suficiente para o SDK.
- Separar rigorosamente: ferramentas/codegen ReXGlue em host x86_64; runtime e C++ gerado cross-compilados para AArch64 com sysroot ArkOS. Nunca exigir codegen no R36S.
- O XEX, dados do jogo e `app/generated/` não estão no Git; o build da aplicação não pode ser concluído sem dados locais legítimos e codegen do usuário.
- Manter `fc3_BUILD_NATIVE_RENDERER=OFF` inicialmente: hooks em `app/src/me` herdados de outro título usam endereços D3D que não são válidos para Far Cry 3.
- Contexto de boot recuperado dos chats: houve um fault de memória guest em `0x13C`; um workaround permitiu avançar além desse ponto no PC, mas o bloqueio posterior foi acesso a `update:\\patch.dat` / `XamShowDirtyDiscErrorUI`. Isso não implementa despacho real de threads do kernel Xbox 360 e não comprova boot funcional no R36S nem gameplay.
- Continuam pendentes imports/serviços HLE Xbox 360, threads, sincronização/eventos/timers, filesystem/patch handling, áudio, input, streaming e integração de runtime.

## 7. Launcher e pacote ArkOS

A branch `feature/arkos-launcher-package` contém uma primeira proposta:
- `farcry3.sh` e estrutura `farcry3/runtime/farcry3`, `farcry3/game/`, `farcry3/config/r36s.ini`.
- Config de referência: 640×480, SDL3/KMSDRM, escala 0.50, 30 FPS, orçamento inicial 384 MiB runtime, 96 MiB texture cache e 32 MiB shader cache.
- Contrato CLI planejado: `farcry3 --game-dir ... --config ... --log ...`.
- Isso é scaffolding de launcher/config, não pacote funcional: executável runtime ainda pendente. A branch não está integrada a main nem à branch GLES.
- Destino final acordado nos chats: instalação como port em `/roms/ports/FARCRY3` com launcher `.sh`; não mexer no ArkOS como sistema operacional.
- Fazer backup antes de qualquer instalação/atualização no aparelho. Espaço livre em /roms é limitado (1.6 GiB na leitura atual).

## 8. CI e evidência

Na consulta às Actions, os workflows mais recentes em 18/12/2026 mostravam:
- runtime graphics probe: sucesso;
- PM4 DRAW_INDX_2→GLES: sucesso;
- GLES triangle/FPS: sucesso;
- ARM64 platform probe: sucesso;
- GLES draw bridge compile: falha nos runs 1 e 2.
Sucesso de CI aqui significa build/teste em runner, não execução física na Mali-G31. O teste PM4 é CPU-side; o bridge compile falhou no run listado. Revalidar estado atual antes de usar esses resultados como baseline de build.

## 9. Restrições e segurança

- Não distribuir nem commitar XEX, ISO, STFS/FAT, dados extraídos, assets, shaders extraídos ou código gerado proprietário.
- Usar apenas cópia legítima local do usuário; manter dados do jogo fora do repositório.
- Não remover/formatar SD, não substituir ArkOS, não instalar pacotes globais nem modificar kernel/drivers globais.
- Preferir Paramiko para SSH/SFTP. Diagnóstico read-only primeiro; backup antes de escrita no R36S.
- Não declarar boot, gameplay, FPS, estabilidade ou renderer físico sem log/captura real do aparelho.

## 10. Backlog priorizado

### P0 — fechar baseline gráfico no hardware
- [ ] Obter/compilar o probe Vulkan ARM64 da branch de probes e executá-lo no R36S.
- [ ] Determinar se há ICD, API version, GPU, features e fila compatíveis com Xenos.
- [ ] Testar KMSDRM/WSI de forma controlada; teste de surface não basta, provar swapchain/acquire/submit/present/restore.
- [ ] Reexecutar SDL3 GLES 3.2/triângulo no hardware e guardar GL_VERSION, GL_RENDERER, GL errors, FPS e logs.
- [ ] Não interromper EmulationStation sem janela de manutenção explícita; qualquer teste que tome KMS master exige plano de restauração.

### P1 — consolidar branches e build
- [ ] Manter `r36s/gles-backend-architecture` como branch de trabalho inicial (descendente de main).
- [ ] Revisar commits/arquivos da branch `feature/arkos-launcher-package`; portar seletivamente docs/probes/launcher para uma branch integrada, sem merge cego.
- [ ] Corrigir CI `r36s-gles-draw-bridge` e confirmar compilação contra headers reais do submódulo fixado.
- [ ] Corrigir toolchain para Clang 18+, sysroot ArkOS e separação host/target.
- [ ] Produzir build Linux ARM64 mínimo que linka SDL3/EGL/GLES ou Vulkan conforme decisão, sem exigir dados do jogo.

### P2 — runtime Xenos e Xbox 360
- [ ] Fechar matriz de imports/HLE e serviços usados pelo boot.
- [ ] Resolver threads, eventos, timers, sincronização e filesystem/patch.
- [ ] Completar backend GPU escolhido e tradutor de shaders.
- [ ] Integrar áudio, controles, streaming, memória e telemetria.
- [ ] Testar boot com dados locais e avançar até gameplay com logs reproduzíveis.

### P3 — distribuição
- [ ] Integrar launcher ArkOS validado.
- [ ] Criar pacote instalável e atualizador seguro em `/roms/ports/FARCRY3`.
- [ ] Validar rollback, logs, saves/cache persistentes e desinstalação.
- [ ] Só publicar build quando houver evidência de execução real no R36S.

## 11. Próxima ação concreta

Retomar na branch `r36s/gles-backend-architecture` e fechar o gate físico de GPU antes de escrever mais abstrações: preparar/obter o binário Vulkan probe compatível com GLIBC 2.30, transferir via Paramiko para `/tmp`, executar primeiro o probe read-only de loader/ICD/device/features/queues e salvar log. Em paralelo, preparar o probe SDL3 GLES sem interromper EmulationStation. Com esses resultados, escolher uma trilha e implementar o próximo componente real; não voltar a produzir testes visuais isolados como substituto de integração Xenos.


## 12. Addendum — probe físico e retomada (25/12/2026)

### Vulkan probe executado no R36S

O artefato `darkzzz-vulkan-probe-r36s-arm64` foi obtido da Actions run #28 da branch `feature/arkos-launcher-package`, ZIP SHA-256 conferido: `bfe07eb40f6c550e07766c45b81fc1316fd764905f680a34a3b589cb5bd3a20f`. Os três executáveis foram enviados por SFTP/Paramiko para `/tmp`; o probe básico foi executado no próprio R36S sem parar EmulationStation.

Saída essencial:

- Loader API: `1.1.0` (requested instance API `1.1.0`).
- Só 2 extensões de instância.
- `VK_KHR_surface`, `VK_KHR_display`, XCB, Wayland e `VK_KHR_get_physical_device_properties2`: ausentes.
- `vkCreateInstance: -9` = `VK_ERROR_INCOMPATIBLE_DRIVER`.

**Conclusão comprovada:** o Vulkan loader padrão do ArkOS não consegue criar uma instância Vulkan nesta instalação. Não há base para integrar o Xenos Vulkan no estado atual. A trilha Vulkan padrão fica bloqueada; ICD privado/driver custom é pesquisa separada, não próximo passo do runtime.

### Próxima trilha recomendada

Como EGL/GLES e o userspace Mali-G31 estão presentes, e existe registro anterior de SDL3 GLES 3.2 funcional no aparelho, a continuação prática é desenvolver o backend GLES real sobre o `PrimitiveProcessor` original. Isso não significa que o renderer Xenos já funcione. O teste de triângulo da CI é apenas artefato auxiliar e não será tratado como progresso de integração do jogo.

### CI draw bridge — falhas identificadas e correções

- A falha inicial do workflow `r36s-gles-draw-bridge` era ausência de `fmt/format.h`; foi corrigida adicionando `libfmt-dev` ao ambiente CI (commit `118c5f5c8986184766e824b1fd268dad3af93124`).
- A execução seguinte passou dessa dependência e revelou que os headers upstream usam `std::endian`, portanto exigem C++20; o target estava configurado incorretamente como C++17.
- Corrigido `platform/r36s/gles/CMakeLists.txt` para `cxx_std_20` no commit `d7acbb470cf02b6341330891c015cd3dcb5e64f5`. A validação CI deste commit ainda precisa ser confirmada.

Backlog atualizado: o probe Vulkan read-only está concluído e bloqueou a rota do loader padrão. Permanecem pendentes WSI/swapchain Vulkan (somente se ICD privado for retomado), execução física controlada do SDL3 GLES se necessária, e principalmente completar a integração de produção do renderer GLES: `IssueDraw`, index/vertex fetch, shader translator, estado, texturas/eDRAM e recursos.

### Continuação aprovada — correções da ponte GLES

Após a autorização para continuar, a análise do workflow mostrou que o erro `std::byteswap` não era resolvido apenas com `-std=c++23`: o runner Ubuntu 24.04 usa libstdc++ do GCC 13, que não disponibilizava essa API C++23. A correção foi fixar GCC 14 explicitamente no workflow `r36s-gles-draw-bridge.yml` (`g++-14` e `CMAKE_CXX_COMPILER=g++-14`). O build passou no run #10, commit `8485172cb18a853d5df7d83fff21ee2d0662d234`.

A ponte `DrawBridge::IssueDraw` foi reforçada no commit `b58abb4bb2a4a1fac0e557f5d3329a2cdea219e8`:
- rejeita explicitamente draws tessellated enquanto não houver tradução de tessellation Xenos;
- verifica o erro GL preexistente para não atribuí-lo ao draw atual;
- valida topologia, contagem e formato de índices;
- ativa/desativa `GL_PRIMITIVE_RESTART_FIXED_INDEX` conforme `host_primitive_reset_enabled`, preservando o estado anterior;
- preserva/restaura o binding de `GL_ELEMENT_ARRAY_BUFFER`;
- mantém o `PrimitiveProcessor` upstream como autoridade para conversão de primitivas e índices.

O contrato de `IndexBufferProvider::Resolve` foi documentado em `abbca5f67d26704c8e6febe3153c97acff168973`: `kGuestDMA` usa shared memory + `guest_index_base`; `kHostConverted` resolve o handle convertido; `kHostBuiltinForAuto/DMA` resolve o buffer built-in + offset. O provider real e o shared-memory GLES ainda não foram implementados; portanto a ponte compilada ainda não é um backend executável integrado.

**Validação atual:** workflow `R36S GLES draw bridge compile` run #11 passou integralmente no commit `b58abb4bb2a4a1fac0e557f5d3329a2cdea219e8`, incluindo checkout do submódulo, instalação de dependências, configuração CMake e compilação do target contra os headers upstream reais. O run #12, que só acrescenta documentação de contrato, estava em execução na última consulta. Isto comprova compilação host do target, não execução GPU física.

### Adapter GLES — memória e índices, primeira implementação

A branch agora contém os primeiros adaptadores concretos do caminho de índices:
- `GlesSharedMemory`: usa a infraestrutura de invalidation/watch do upstream sem alocar um espelho GPU de 512 MiB. `UploadRanges` marca páginas válidas; os consumidores iniciais leem memória guest pela CPU e fazem upload seletivo. Isto **não** substitui a futura implementação de vertex fetch/texturas em GPU.
- `GlesPrimitiveProcessor`: deriva do `PrimitiveProcessor` upstream e configura capacidades GLES 3 (índices 32-bit, triangle fans e line loops nativos; quad lists convertidos; expansão de point/rectangle ainda não suportada pelo shader pipeline).
- Guest DMA: só aceita índices que já estejam em endian host (`host_shader_index_endian == kNone`), lê apenas o intervalo requisitado da memória física e o envia para um EBO reutilizável via `glBufferData`. Isso evita reservar 512 MiB de memória GPU.
- Índices convertidos e built-in: staging CPU temporário e buffers GL próprios; staging é liberado logo após o upload; buffers convertidos são limpos no fim do frame.
- `DrawBridge` rejeita explicitamente todos os `host_vertex_shader_type` não-kVertex (tessellation, point-sprite e rectangle expansion) até que existam shaders equivalentes; restaura primitive-restart e binding EBO após cada draw.

A validação de compilação host e cross-compile ARM64 encontrou que `PrimitiveProcessor::memory_` é privado; a classe GLES passou a reter a referência `guest_memory_` recebida no construtor. A falha foi corrigida.

**Validação ARM64:** workflow `R36S ARM64 platform probe` run #58 passou integralmente no commit `3556e020d22926bc052f72cc12856fb323727db0`. Compilou `r36s_probe` e os objetos da ponte GLES com GCC 14 AArch64; `readelf` confirmou arquitetura AArch64 nos objetos e executável. Isto é cross-compilation, não execução física do renderer.

**Próximo bloqueio técnico:** o provider de índices agora existe, mas ainda não há CommandProcessor GLES integrado, vertex fetch/binding de atributos, tradutor de shaders, pipeline de pixel/fragment, textura, render target/eDRAM ou apresentação final. `GlesSharedMemory` é deliberadamente CPU-only até cada consumidor implementar upload seletivo. Nenhum binário do jogo foi gerado nem enviado ao aparelho.

Validação adicional: o workflow `R36S GLES draw bridge compile` run #31 também passou integralmente no commit `3556e020d22926bc052f72cc12856fb323727db0`. Assim, a versão que inclui o provider de índices e o tracker de memória passou tanto no compilador host GCC 14 quanto no cross-compiler AArch64 GCC 14.

### Shader translation — first real code and regression

The branch now includes `GlesShaderTranslator` and a pinned static SPIRV-Cross dependency:
- SPIRV-Cross release tag `vulkan-sdk-1.4.363.0`, immutable commit `f11ba9f0b21ba8fc15153d50a2a1ae31ab1cf8f7`.
- The wrapper selects GLSL ES 3.20, validates the requested SPIR-V stage, remaps descriptor-set resources into GLES UBO/SSBO/image/texture binding namespaces, combines separate image/sampler pairs and checks required extensions against caller-supplied device capabilities.
- Unsupported resource classes fail closed. Clip-space correction and Y flip are explicit options.
- Added host CTest fixtures for vertex UBO remapping and fragment separate-image/sampler combination.
- Added `THIRD_PARTY_NOTICES.md` with the dependency version and dual-license notice.

**Validation:** host workflow `R36S GLES draw bridge compile` run #50 passed, including CMake configure, compilation, generated synthetic SPIR-V fixtures, and CTest shader translation regression on commit `3e153b6d81a5cc10fb933840b7b6c008f576d961`.

This is the first shader translation layer, not yet a real game shader pipeline. No Xenos microcode from the user's game has been tested through this wrapper; it is not yet connected to the upstream `Shader` cache or GLES CommandProcessor, and GLSL has not yet been compiled by the R36S Mali driver. Physical GLES capability discovery and actual game shader verification remain next.

Cross-validation adicional: workflow `R36S ARM64 platform probe` run #77 passou no mesmo commit `3e153b6d81a5cc10fb933840b7b6c008f576d961`, compilando também o static translator SPIRV-Cross e confirmando arquitetura AArch64 nos artefatos do target. Portanto, a versão com a camada SPIR-V -> GLSL ES passa no build host + CTest e no cross-compile AArch64. Ainda não foi executada no R36S.

### Probe físico EGL/GLES 3.2 — compilado, aguardando execução

Foi criado `platform/r36s/gles_capability_probe.cpp` e workflow `.github/workflows/r36s-egl-capability-probe.yml`.
- Executável ARM64 carrega dinamicamente `libEGL.so.1`, `libGLESv2.so.2` e `libgbm.so.1` do próprio ArkOS/Mali; não liga contra Mesa no alvo.
- Tenta abrir `/dev/dri/card0`, criar display GBM e um pbuffer EGL 16×16. Não cria janela, não faz modeset, não usa KMS pageflip e não interrompe EmulationStation.
- Registra GL_VERSION/RENDERER/VENDOR/GLSL, limites SSBO/UBO/textura/imagem/atributos/render targets e a lista completa de extensões.
- Binário cross-compilado com Debian Buster e GLIBC compatível com alvo <=2.30; workflow run #4 passou, artefato SHA-256 `5065a2a5d26dd5372b39f63ce93363f41817f4cddff4e7c95e61e7be7c2674d9`.

A execução física no R36S ainda não foi confirmada. O próximo passo é transferir para `/tmp` por Paramiko e executar o pbuffer; nenhuma alteração persistente no ArkOS é necessária.


## 13. Addendum — EGL/GLES capability probe executado fisicamente (26/12/2026)

O artefato ARM64 foi validado por SHA-256, enviado por SFTP/Paramiko e executado em `/tmp` no R36S. Probe read-only com GBM + EGL pbuffer 16×16; sem KMS modeset/pageflip e sem interromper EmulationStation. Resultado: exit code 0, `RESULT=EGL_GLES_CONTEXT_OK`.

Capabilities medidas no driver ARM Bifrost r13p0-01rel0: EGL 1.4; OpenGL ES 3.2; GLSL ES 3.20; renderer Mali-G31; GL error 0.

Limites relevantes: SSBO bindings 70; combined shader storage blocks 35; max SSBO block 256 MiB; **vertex shader storage blocks 0**; fragment shader storage blocks 35. UBO bindings 72, max uniform block 16 KiB. Texture units 16 vertex / 16 fragment / 96 combined. Image units 8 (0 vertex, 8 fragment). Vertex attributes 16; draw buffers/color attachments 4; max samples 16.

Extensões relevantes enumeradas: `GL_EXT_shader_pixel_local_storage`, `GL_ARM_shader_framebuffer_fetch`, `GL_OES_shader_image_atomic`, `GL_EXT_draw_elements_base_vertex`, além de tessellation/geometry shader. Não foi encontrada extensão conhecida de fragment shader interlock na lista reportada.

### Consequências técnicas

- Vertex shader não pode usar SSBO no Mali-G31; o limite é zero. O helper de shared memory upstream baseado em SSBO não pode ser usado diretamente no vertex stage.
- Fragment SSBO é suportado dentro dos limites medidos, mas isso não prova equivalência às operações EDRAM/output-merger do Xenos.
- O shader translator agora recebe limites SSBO por estágio e aplica vertex=0 / fragment=35, recusando shaders incompatíveis antes de gerar GLSL que o driver não pode executar.
- Pixel local storage e framebuffer fetch são candidatos de pesquisa para EDRAM, não substitutos comprovados de fragment interlock.
- Próximo caminho para vertex fetch: staging CPU seletivo para atributos GLES ou representação alternativa compatível com o vertex stage; medir custos e preservar endian, formatos e bounds.

Este probe valida criação de contexto e capabilities do driver real. Não valida shaders Xenos reais, renderer, boot ou gameplay de Far Cry 3.


## 14. Addendum — selective vertex fetch and EDRAM capability path (26/12/2026)

### Vertex fetch without vertex-stage SSBO

The branch now contains a first bounded CPU-staging path:
- `GlesPrimitiveProcessor::GetVertexIndexRange` derives the effective min/max vertex index from auto-indexed draws or the processed index stream (guest DMA / host converted), skips fixed primitive restart values, applies the Xenos 24-bit vertex-index mask and includes `VGT_INDX_OFFSET`.
- The caller must compute this range before `Resolve`, because converted index staging is released after the EBO upload. The DMA adapter-index case is explicitly rejected until the original guest vertex IDs can be reconstructed.
- `GlesVertexFetch` consumes the upstream `Shader::VertexBinding`, validates the selected span against the fetch constant and guest shared-memory bounds, applies fetch endian transforms, copies only the active vertex span and uploads it into a per-binding GLES stream VBO.
- A conservative direct attribute subset is supported. Xenos formats requiring custom unpack, exponent adjustment, unsupported signed RF modes, negative offsets and unsupported input classes fail closed.
- For indexed integration, the adapter returns `base_vertex = VGT_INDX_OFFSET - min_effective_vertex` and `guest_vertex_index_bias = min_effective_vertex`. The future shader path must add the bias back to GLES vertex ID to preserve Xenos r0 semantics. `DrawBridge` is not yet wired to this path; no production draw is claimed.
- 32-bit element indices are normalized to the low 24 Xenos vertex-index bits before GLES EBO upload, preserving the fixed restart sentinel.

### EDRAM capability investigation

- Added `GlesEdramCapabilities` to query `GL_EXT_shader_pixel_local_storage`, PLS fast/max size, `GL_ARM_shader_framebuffer_fetch`, its MRT capability, depth/stencil framebuffer-fetch extension and fragment interlock extension names.
- Added a compatibility gate for the narrow framebuffer-fetch color case (UNORM, single sample, attachment count/MRT capability) and a PLS scratch-size candidate query. These are capability helpers only; no PLS or framebuffer-fetch shader path is enabled.
- Assessment in `docs/GLES-SHADER-PORTING.md`: PLS may hold limited per-pixel intermediate state within a flush-free render-pass lifetime, but is not addressable Xenos EDRAM and has layout/output restrictions. ARM framebuffer fetch only exposes prior color at attachment 0, with UNORM format constraints and implementation-dependent MSAA aggregation unless per-sample fetch is used. Neither replaces fragment interlock or general EDRAM semantics.

### Validation state

- Host GLES compile/translation regression run #61 passed on commit `38a92e9c043315ce107dc8056820812d2940779e`, including the new VBO and EDRAM capability source files.
- Host run #74 passed on commit `e90305fd4d69a57f64f8948966265c502d69dc5d`, including the index-range scanner and corrected base-vertex/index-bias handling.
- ARM64 cross-compile run #102 passed on commit `e90305fd4d69a57f64f8948966265c502d69dc5d`.
- 24-bit index normalization, allocation hardening and explicit result-register -> GLES input-location mapping passed host run #81 and ARM64 run #109 on commit `ce1adf942693c71aab18336de25db7de4f230170`.
- The extended physical EGL/GLES probe (including PLS size and ARM framebuffer-fetch MRT query) compiled successfully in workflow run #7; artifact SHA-256 `00d479639cb49fdc542e13432cac4a51b9ee2e384be592375acfe27f5e45263d`. Physical execution is pending the Desktop Commander review action for the read-only Paramiko transfer/run.

No Far Cry 3 Xenos shader has yet been compiled by Mali, and no real game draw, boot or gameplay has been validated.
