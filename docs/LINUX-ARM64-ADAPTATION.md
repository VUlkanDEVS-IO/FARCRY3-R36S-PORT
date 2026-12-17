# Adaptação Linux ARM64 — R36S / ArkOS

## Resultado da auditoria do upstream

Base fixada: `barbaruiva25/fc3-nx` em
`fd4f80cce3f96b0114d3977679c3a046ba0fae0f`.

O SDK em `sdk/CMakeLists.txt` já classifica Linux AArch64 como
`linux-arm64`, habilita o backend Vulkan por padrão em Linux e define
`REX_PLATFORM_LINUX=1`. Portanto, não é necessário portar Horizon/libnx
para o R36S: o alvo correto é o caminho Linux nativo do SDK.

**Restrição do compilador:** o SDK exige Clang 18+ para Linux. GCC é aceito
apenas na exceção `REXGLUE_PLATFORM_SWITCH`. O toolchain anterior que
selecionava `aarch64-linux-gnu-g++` era incompatível e foi corrigido para
Clang cross-target.

## Separação de builds

1. Host x86_64: compilar ferramentas ReXGlue e executar codegen a partir do
   XEX local do usuário. O codegen gera centenas de MB de C++ e não deve rodar
   no R36S.
2. Target Linux AArch64: compilar SDK, runtime e código gerado com Clang
   cross-target, usando sysroot real do ArkOS.
3. Target runtime: ELF AArch64. O alvo preferencial é GLIBC <= 2.30; se uma
   dependência exigir versão maior, usar o runtime privado em
   `/opt/glibc-2.42`, sem substituir a GLIBC global.

O submódulo upstream contém a fonte e os manifests, mas não contém o XEX,
os arquivos de dados nem o diretório `app/generated/`. Sem os dados locais
do usuário e sem o resultado do codegen, o CMake da aplicação falha
intencionalmente: `app/generated/rexglue.cmake` é obrigatório.

## Renderer e GPU

O build de jogo deve manter `fc3_BUILD_NATIVE_RENDERER=OFF` inicialmente.
A documentação do upstream avisa que os hooks herdados em `app/src/me`
contêm endereços de Direct3D de outro título e não podem ser ativados sem
redescoberta para FC3.

Com o renderer nativo FC3 desligado, o jogo usa o plugin Xenos do ReXGlue.
No Linux, o SDK seleciona Vulkan por padrão. A validação SDL3/GLES anterior
só prova que SDL3 consegue criar contexto GLES no R36S; ela não substitui
Vulkan e não prova compatibilidade do plugin Xenos.

### Auditoria real do R36S (17/12/2026)

Consultas executadas no próprio ArkOS via SSH USB OTG, com saída confirmada:

- Kernel: `Linux r36s 4.4.189`, arquitetura `aarch64`.
- GLIBC do sistema: `2.30`.
- `/dev/mali0` existe; o uevent aponta para o driver de plataforma
  `/sys/bus/platform/drivers/mali`.
- O uevent do dispositivo informa `arm,malit602` e fallback `arm,mali-midgard`;
  a identificação exata da GPU deve ser confirmada pelo probe/runtime, não
  somente pelo nome de compatibilidade no DT.
- `/dev/dri/card0` e `/dev/dri/renderD128` existem.
- `libgbm.so.1` e `libdrm.so.2` estão disponíveis pelo linker cache.
- O loader Vulkan do sistema é `libvulkan.so.1.1.114`; não há
  `vulkaninfo` no PATH, `/usr/share/vulkan/icd.d` nem
  `/usr/include/vulkan` nos caminhos consultados.
- A biblioteca de sistema é o driver Mali Bifrost G31 `rxp0`, não o ICD
  Vulkan MaliSX2.
- `/opt/glibc-2.42` existe, mas a existência do diretório não confirma ainda
  que o loader privado possa executar o runtime do port.

**Conclusão inicial:** o kernel tem o driver proprietário Arm Mali/kbase,
e o userspace tem DRM/GBM; o loader Vulkan isolado não fornece um ICD.
O backend Xenos Vulkan ficou inicialmente bloqueado, mas uma opção adicional
foi encontrada: empacotar um ICD Vulkan MaliSX2 privado por processo.

### Candidato real: MaliSX2 0.7.1

O projeto oficial `bmdhacks/malisx2` publica um tarball Linux ARM64
`malisx2-0.7.1-aarch64.tar.gz`, publicado em 14/12/2026:

- URL:
  `https://github.com/bmdhacks/malisx2/releases/download/v0.7.1/malisx2-0.7.1-aarch64.tar.gz`
- Tamanho: 5,498,101 bytes (aprox. 5,3 MiB).
- SHA-256 oficial:
  `1d1aca39b50db6d6baa563016a1d5ee85363a6bdee76f1adfbb792deb04efa26`.
- O tarball contém `libvulkan_malisx2.so` (15,723,032 bytes),
  `malisx2_icd.aarch64.json`, `MANIFEST.json` e
  `run-with-malisx2.sh`.
- O release declara suporte a Mali-G31 e informa que 0.7.1 passou a fazer
  fallback para a chamada de alocação antiga quando o kernel Mali não possui
  a chamada nova. O README declara suporte ao driver de kernel Arm kbase e
  não cobre Panfrost/Panthor.
- O pacote Linux exige GLIBC >= 2.34, libdrm e libgbm. O R36S tem GLIBC 2.30,
  mas libdrm/libgbm já estão presentes e foi encontrado o diretório
  `/opt/glibc-2.42`; falta verificar o arquivo de loader e executar o pacote
  usando esse runtime privado.
- O script oficial `run-with-malisx2.sh` configura
  `VK_DRIVER_FILES` e `VK_ICD_FILENAMES` só para o processo chamado,
  criando manifest alternativo em `/tmp` quando necessário. Não substitui
  bibliotecas do sistema nem modifica o loader global.

**Limitação crítica:** o README do próprio MaliSX2 diz que o driver foi
desenvolvido primeiro para ARMSX2 e implementa apenas as entradas Vulkan
usadas por esse emulador; outras entradas podem registrar erro e falhar.
Portanto, suporte à GPU + criação de VkInstance não garante que o renderer
Xenos do Far Cry 3 tenha a cobertura de API necessária. É obrigatório testar
as extensões, features, criação do dispositivo, comandos e apresentação que
o plugin Xenos realmente usa.

### Estratégia do instalador DARKZzz (ainda não integrada)

O mecanismo mais seguro é um bootstrap privado, não um instalador de sistema:

1. Mostrar o banner DARKZzz no terminal.
2. Criar diretório exclusivo em `/tmp/darkzzz-fc3-<pid>`.
3. Baixar o tarball oficial de 5,5 MB, validar o SHA-256 fixo e rejeitar
   arquivos inválidos.
4. Extrair com validação de caminhos e usar o ICD MaliSX2 somente no processo
   do jogo. Se necessário, iniciar o runtime com o loader privado
   `/opt/glibc-2.42` e seu library path, nunca substituir `/lib` ou
   `/usr/lib`.
5. Antes do jogo, verificar `/dev/mali0`, `libdrm`, `libgbm`, a versão
   GLIBC e a identificação GPU. Em caso de incompatibilidade, parar com
   mensagem/log claro; não tentar GLES automaticamente.
6. Executar probe Vulkan e validar `VkInstance`, GPU, extensões/features,
   `VkDevice`, fila gráfica e a superfície/swapchain de apresentação que
   o Xenos usa.
7. Ao sair, aguardar o processo e apagar o diretório temporário com `trap`.
   O cache de shaders/pipelines e saves deve permanecer no diretório de dados
   do port, nunca em `/tmp`.

O instalador deve poder ser desativado e não deve atualizar o kernel, instalar
pacotes via apt, alterar symlinks globais ou sobrescrever o Mali GLES do
ArkOS. A primeira implementação deverá ser um teste de compatibilidade
separado; só ativar no launcher principal depois de passar o probe Vulkan
real no R36S e um teste do renderer Xenos.

### Prova de execução ainda pendente

O arquivo de release foi baixado no PC e o SHA-256 conferido; o conteúdo do
tarball e o script do fornecedor foram inspecionados. A cópia temporária para
`/tmp` do R36S e o comando `run-with-malisx2.sh --check` estão aguardando
aprovação no Desktop Commander. Portanto, ainda não declarar que o MaliSX2
inicializa Vulkan no nosso aparelho.

## Estado do boot upstream

Não usar o resumo antigo do README como único diagnóstico. O documento
`docs/fc3/DIAGNOSTICO-BOOT-0x13C.md` no commit fixado registra que o fault
0x13C foi ultrapassado por um workaround no app e que o bloqueio posterior
passou a ser `update:\\patch.dat` / `XamShowDirtyDiscErrorUI`. O workaround
não implementa despacho real de threads do kernel; o boot em PC não equivale
a gameplay validado.

## Configuração de cross compile

O toolchain `cmake/r36s-linux-aarch64.cmake` agora seleciona Clang e exige
`R36S_SYSROOT`. Isso corrige a incompatibilidade de compilador, mas ainda
não constitui um build completo: faltam integrar o submódulo ao pipeline
de build, fornecer sysroot ArkOS, código gerado do XEX do usuário e validar
todas as bibliotecas de destino (SDL3, Vulkan, DRM e áudio).

## Próximos marcos verificáveis

- [x] Confirmar que o SDK contém target Linux ARM64.
- [x] Corrigir toolchain para a exigência Clang do SDK.
- [x] Fixar a compilação para exigir sysroot explícito.
- [x] Auditar loader, driver Mali kbase, dispositivos DRM e bibliotecas GBM/DRM.
- [x] Encontrar um ICD Mali-G31 que anuncia suporte para kernels Mali antigos.
- [x] Baixar no PC e conferir o SHA-256 oficial do tarball MaliSX2 0.7.1.
- [ ] Executar o instalador temporário MaliSX2 e `--check` no R36S.
- [ ] Validar GLIBC 2.42 privado e carregamento do ICD.
- [ ] Executar probe Vulkan no R36S e validar dispositivo/fila/superfície.
- [ ] Confirmar se o subset Vulkan de MaliSX2 cobre o renderer Xenos.
- [ ] Automatizar build host do SDK/codegen sem incluir dados do jogo no Git.
- [ ] Cross-build AArch64 do executável completo com sysroot ArkOS.
- [ ] Resolver o bloqueio de dados/patch no boot Linux e validar serviços de thread.
- [ ] Testar boot, áudio, input, streaming de mundo e gameplay no R36S.


### Integração da superfície no fc3-nx

Leitura dos fontes do commit upstream fixado:

- `sdk/include/rex/ui/vulkan/api.h` define, em GNU/Linux,
  `VK_USE_PLATFORM_XCB_KHR` e `VK_USE_PLATFORM_WAYLAND_KHR`.
- `sdk/src/ui/vulkan/vulkan_instance.cpp` só solicita
  `VK_KHR_xcb_surface` e `VK_KHR_wayland_surface` nas builds Linux.
- `sdk/src/ui/vulkan/vulkan_presenter.cpp` cria superfícies com
  `vkCreateXcbSurfaceKHR` ou `vkCreateWaylandSurfaceKHR`; não há ramo
  `VK_KHR_display`/DRM/KMS identificado.
- `sdk/src/ui/window_sdl.cpp` constrói `XcbWindowSurface` ou
  `WaylandSurface` a partir das propriedades da janela SDL.

O launcher ArkOS seleciona `SDL_VIDEODRIVER=kmsdrm`, não X11 nem Wayland.
Assim, mesmo que MaliSX2 inicialize e enumere a Mali-G31, a aplicação Linux
atual não tem uma ponte de superfície para o display KMS/DRM. O próximo
trabalho no SDK será implementar uma superfície Linux DRM/display (usando
`VK_KHR_display` que o MaliSX2 oferece no seu WSI Linux), ou uma solução
alternativa de janela leve e comprovada. Não adicionar Xorg como dependência
sem avaliar memória/latência no RK3326.

### Cobertura Vulkan do MaliSX2

O README oficial de `bmdhacks/malisx2` informa que o projeto foi desenhado
primeiro para ARMSX2 e implementa as entradas Vulkan usadas por esse
emulador; entradas não implementadas registram e falham. Logo, o driver não
é comprovadamente um ICD Vulkan universal para o Xenos do ReXGlue. A
compatibilidade de API precisa ser comparada com as funções e extensões
efetivamente requisitadas pelo Xenos antes de ativá-lo para o jogo.


### Requisito adicional do loader Vulkan e nível de API

O SDK ReXGlue define `VulkanDevice::kHighestUsedApiMinorVersion` como
Vulkan 1.3 (`VK_MAKE_API_VERSION(0, 1, 3, 0)`) em
`sdk/include/rex/ui/vulkan/device.h`. O loader ArkOS 1.1.114 não é adequado
para chamadas Vulkan 1.2/1.3 e para o WSI layer moderno.

A PR mesclada
[ArkOS4Clone #528 — Vulkan loader 1.4.309](https://github.com/lcdyk0517/arkos4clone/pull/528)
documenta um loader ARM64 compilado em GLIBC 2.30, com requisito de símbolo
GLIBC_2.17 e sem dependência de libstdc++. Isso permite estudar o carregamento
privado lado a lado com o runtime GLIBC 2.42, sem substituir o loader do SO.
Para o instalador do port, buscar o loader como artefato fixado e validado
por hash, manter em `/tmp` e exportar `LD_LIBRARY_PATH`/invocar o loader
privado apenas para o processo do jogo. O asset binário ainda precisa ser
obtido e a licença/redistribuição confirmada antes de incorporá-lo ao pacote.

### Direção recomendada para a superfície Vulkan

MaliSX2 no Linux declara WSI `VK_KHR_display` integrado ao próprio driver.
A rota de baixo custo para o ArkOS é investigar uma superfície
`DrmDisplaySurface` em ReXGlue que crie a apresentação com
`vkCreateDisplayPlaneSurfaceKHR`, em vez de tentar iniciar X11/Wayland no
RK3326. Essa mudança requer adicionar `VK_KHR_display` às extensões de
instância, carregar as funções de enumeração de displays/modos/planes, criar
o display surface e integrar o ciclo de vida com a janela SDL/KMS existente.
Ainda é preciso decidir como adquirir o display/KMS sem conflito com
EmulationStation e como restaurar o estado do display na saída.

A ordem de validação recomendada agora é:

1. Executar somente `run-with-malisx2.sh --check` no R36S, em diretório
   temporário, e confirmar driverInfo/GPU detectada.
2. Usar o loader Vulkan 1.4.309 privado e um probe próprio para
   `VkInstance`, extensões, `VkPhysicalDevice`, `VkDevice` e fila.
3. Provar `VK_KHR_display`, enumeração de display/plane, surface e swapchain
   com o aparelho em KMS, ainda sem Far Cry 3.
4. Implementar a superfície no SDK ReXGlue e testar um programa Vulkan
   mínimo com janela fullscreen 640x480.
5. Comparar a lista de comandos/extensões de que o Xenos realmente necessita
   com a cobertura do MaliSX2; só então executar o renderer Xenos.
6. Por último, integrar downloader/validação SHA/extração em `/tmp`/trap
   cleanup no launcher DARKZzz.

Não iniciar pela instalação global, troca do kernel ou backend Xenos GLES:
há agora um caminho Vulkan experimental que é potencialmente mais barato,
mas ainda tem três riscos mensuráveis — ABI/runtime, cobertura da API e WSI
DRM/display.
