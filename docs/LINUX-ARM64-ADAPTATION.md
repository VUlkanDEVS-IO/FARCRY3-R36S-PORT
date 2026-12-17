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
3. Target runtime: ELF AArch64 com requisito GLIBC <= 2.30 e dependências
   resolvidas no próprio aparelho.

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

Consulta executada no próprio ArkOS via SSH USB OTG, com saída confirmada:

- `uname -m`: `aarch64`.
- `getconf GNU_LIBC_VERSION`: `glibc 2.30`.
- `vulkaninfo`: não encontrado no PATH.
- `/usr/share/vulkan/icd.d`: não existe.
- `/usr/include/vulkan`: não existe.
- `/usr/lib/aarch64-linux-gnu/libvulkan.so.1` existe e aponta para
  `libvulkan.so.1.1.114`.

**Conclusão:** o sistema tem apenas o loader Vulkan visível nesta auditoria;
nenhum manifest ICD ou headers foi encontrado nos caminhos consultados.
Não há prova de driver Vulkan Mali-G31 funcional, nem enumeração de GPU,
criação de VkDevice ou swapchain. Portanto, o backend Xenos Vulkan permanece
bloqueado até identificar/instalar uma pilha de driver compatível com o
kernel 4.4.189 e validar um probe Vulkan completo. Não tratar SDL3/GLES como
fallback automático do renderer Xenos.

Antes de compilar/instalar o jogo, executar no R36S um probe Vulkan real:
- criar VkInstance;
- enumerar VkPhysicalDevice;
- registrar nome, API version, driver e extensões;
- consultar features e limites exigidos pelo renderer;
- criar VkDevice e uma fila gráfica;
- criar superfície/swapchain compatível com a sessão KMS/SDL do aparelho,
  se o backend usar apresentação via superfície.

A existência de `libvulkan.so` sozinha não é evidência de ICD utilizável.
Se Vulkan não funcionar, o caminho Xenos atual fica bloqueado; GLES não é
um substituto automático. Será necessário portar um backend Xenos para GLES
ou disponibilizar uma pilha Vulkan funcional compatível com o kernel ArkOS.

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
- [x] Auditar loader/ICD/headers Vulkan visíveis no R36S; driver ainda não validado.
- [ ] Executar probe Vulkan no R36S e validar dispositivo/fila/superfície.
- [ ] Automatizar build host do SDK/codegen sem incluir dados do jogo no Git.
- [ ] Cross-build AArch64 do executável completo com sysroot ArkOS.
- [ ] Resolver o bloqueio de dados/patch no boot Linux e validar serviços de thread.
- [ ] Testar boot, áudio, input, streaming de mundo e gameplay no R36S.
