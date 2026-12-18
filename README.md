# FARCRY3-R36S-PORT

Port experimental de **Far Cry 3 (Xbox 360)** para o **R36S / ArkOS**, reaproveitando a recompilação estática PowerPC→C++ do projeto [fc3-nx](https://github.com/barbaruiva25/fc3-nx).

> **Estado atual: bootstrap da adaptação R36S. Ainda não existe build jogável para o R36S.**
>
> O projeto de origem é um port para Nintendo Switch. Esta árvore mantém essa base como submódulo fixado em um commit conhecido e desenvolve a plataforma Linux ARM64 separadamente.

## Arquitetura pretendida

1. A cópia legítima do usuário fornece o `default.xex` e os arquivos de dados; nenhum conteúdo do jogo é distribuído aqui.
2. ReXGlue recompila o código PowerPC do XEX para C++.
3. O runtime Xbox 360 e o emulador Xenos da base são adaptados para Linux ARM64.
4. O executável Linux é empacotado para ArkOS e lançado como port pela EmulationStation.

## Hardware-alvo

- Rockchip RK3326, CPU ARM Cortex-A35 (AArch64)
- GPU Mali-G31 Bifrost
- 1 GB de RAM
- Tela 640×480

A disponibilidade real de Vulkan, EGL/Wayland e SDL3 depende da imagem ArkOS e dos drivers instalados no aparelho. O projeto não presume que o driver padrão ofereça Vulkan.

## Estado de engenharia

- [x] Repositório R36S criado.
- [x] Base fc3-nx vinculada como submódulo, com commit fixado.
- [x] Toolchain CMake para Linux AArch64/Cortex-A35.
- [x] Utilitário nativo de diagnóstico de CPU, memória, DRM, SDL3 e Vulkan.
- [ ] Capturar diagnóstico real do R36S.
- [ ] Confirmar ABI e bibliotecas disponíveis no ArkOS instalado.
- [ ] Separar ferramentas de codegen host x86_64 do runtime target ARM64.
- [ ] Compilar o runtime e o título para Linux ARM64.
- [ ] Resolver renderer Xenos e apresentar frames no Mali-G31.
- [ ] Medir memória, desempenho, estabilidade e compatibilidade de controles.
- [ ] Gerar pacote instalável em `/roms/ports/FARCRY3`.

## Começar

O diagnóstico independente pode ser compilado com o toolchain cross AArch64:

```sh
cmake -S . -B out/probe-r36s -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/r36s-linux-aarch64.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build out/probe-r36s
```

O binário resultante fica em `out/probe-r36s/platform/r36s/r36s_probe`. Consulte [docs/DEVICE-PROBE.md](docs/DEVICE-PROBE.md).

## Base e licenças

- [Origem fc3-nx](docs/UPSTREAM-BASE.md)
- [Plano de adaptação R36S](docs/R36S-PORTING-PLAN.md)
- [Arquitetura do backend Xenos → GLES](docs/GLES-BACKEND-ARCHITECTURE.md)
- Código deste projeto: GPL-3.0; consulte [LICENSE](LICENSE).
- O submódulo mantém os avisos de licença e terceiros próprios da base original.

Não distribua XEX, ISO, arquivos STFS/FAT, shaders extraídos, código gerado do jogo ou assets proprietários.