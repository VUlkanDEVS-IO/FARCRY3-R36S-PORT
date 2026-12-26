# FARCRY3-R36S-PORT

Port experimental de **Far Cry 3 (Xbox 360)** para **R36S / ArkOS**, usando a recompilação estática PowerPC→C++ do projeto ReXGlue/fc3-nx.

> **Estado: engenharia do backend em andamento. Ainda não existe build jogável nem pacote instalável validado no R36S.**

## Base preservada

- Bootstrap original: [`4c5d67c`](https://github.com/VUlkanDEVS-IO/FARCRY3-R36S-PORT/commit/4c5d67cef1794fb8a8d6acec174b175ad2430e7c).
- Branch ativa de engenharia: `r36s/gles-backend-architecture`.
- A branch padrão `main` permanece preservada; não é o local de integração do trabalho GLES atual.
- A branch `feature/arkos-launcher-package` permanece separada e não foi mesclada automaticamente.
- Auditoria e instruções de retomada: [docs/RESUME-2026-12-26.md](docs/RESUME-2026-12-26.md).

## Hardware e evidências reais

Alvo: RK3326 / Cortex-A35, Mali-G31 Bifrost, 1 GB nominal, tela 640×480, ArkOS.

- Vulkan do sistema: probe físico retornou `VK_ERROR_INCOMPATIBLE_DRIVER`; o loader padrão não encontrou ICD funcional.
- EGL/GBM: probe físico read-only criou um pbuffer e retornou `EGL_GLES_CONTEXT_OK`.
- Driver medido: Mali-G31, EGL 1.4, OpenGL ES 3.2, GLSL ES 3.20.
- A confirmação de EGL/GLES não significa que o renderer Xenos esteja completo ou que o jogo execute.

## Backend GLES em desenvolvimento

A branch de engenharia contém:

- Gestão inicial de contextos EGL/SDL3.
- Draw bridge sobre o `PrimitiveProcessor` original, sem duplicar o parser PM4.
- Adaptadores iniciais de memória guest, índices e vertex fetch.
- Tradução inicial SPIR-V → GLSL ES 3.20 usando SPIRV-Cross fixado.
- Pipeline de shader Xenos e testes de limites/recursos em desenvolvimento.
- Workflows de compilação host e ARM64.

Limitações ainda abertas:

- Integração completa com o `CommandProcessor::IssueDraw` do runtime.
- Equivalência dos recursos de shader Xenos; o R36S medido reportou zero vertex shader storage blocks.
- Estados de rasterização, texturas e formatos tiled, eDRAM, render targets, resolves e MSAA.
- Integração final de áudio, input, streaming, memória e boot do título.

## Regras do projeto

1. Preservar o histórico e as branches existentes; sem reset ou force-push.
2. Usar o XEX e os dados do jogo fornecidos localmente pelo usuário, mantendo-os fora do Git e dos artefatos públicos.
3. Separar codegen x86_64 host do runtime Linux AArch64 target.
4. Não modificar kernel, drivers ou bibliotecas globais do ArkOS para experimentar.
5. Não declarar boot, gameplay, FPS ou estabilidade física sem logs coletados no R36S.
6. O destino final é um port do EmulationStation em `/roms/ports/FARCRY3`, não um sistema operacional separado.

## Documentação

- [Plano de porting R36S](docs/R36S-PORTING-PLAN.md)
- [Arquitetura do backend Xenos → GLES](docs/GLES-BACKEND-ARCHITECTURE.md)
- [Implementação do command processor GLES](docs/GLES-COMMAND-PROCESSOR-IMPLEMENTATION.md)
- [Portabilidade de shaders](docs/GLES-SHADER-PORTING.md)
- [Diagnóstico do dispositivo](docs/DEVICE-PROBE.md)
- [Baseline e retomada atual](docs/RESUME-2026-12-26.md)

## Licenças e dados

Este repositório mantém o código e os avisos de terceiros. Respeite GPL-3.0 e as licenças dos subprojetos. Não distribua XEX, ISO, STFS/FAT, dados extraídos, assets, shaders extraídos ou código gerado proprietário.
