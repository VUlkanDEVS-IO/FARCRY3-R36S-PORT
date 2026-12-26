# GLES Command Processor — integração real

Data: 2026-12-26  
Branch: `r36s/gles-backend-architecture`  
Upstream fixado: `barbaruiva25/fc3-nx@fd4f80cce3f96b0114d3977679c3a046ba0fae0f`

## Objetivo

Implementar um backend GLES 3.2 que seja selecionável pelo runtime e receba os mesmos pacotes PM4/Xenos do backend Vulkan. O parser de comandos e a semântica Xenos permanecem no upstream; não criar um segundo parser PM4.

## Contrato confirmado no upstream

`rex::graphics::GraphicsSystem` possui dois pontos de extensão obrigatórios:

- `CreateProvider(bool with_presentation)`
- `CreateCommandProcessor()`

O método `SetupGuestGpu` chama `CreateProvider(false)` se necessário, cria o command processor e chama `Initialize()`. Portanto, um backend GLES precisa de um provider válido mesmo no caminho headless. A criação de um `GraphicsSystem` isolado não é suficiente.

`rex::graphics::CommandProcessor` exige a implementação concreta de:

- `SetupContext()` e `ShutdownContext()`
- `IssueSwap(frontbuffer_ptr, width, height)`
- `LoadShader(shader_type, guest_address, host_address, dword_count)`
- `IssueDraw(primitive_type, index_count, index_buffer_info, major_mode_explicit)`
- `IssueCopy()`

O caminho original já processa `DRAW_INDX` e `DRAW_INDX_2`; o método virtual `IssueDraw` é o ponto de entrada do backend. Não substituir o dispatcher.

## Recursos GLES existentes no port

- `GlesSharedMemory`: implementação CPU-visible do contrato de invalidação de memória guest.
- `GlesPrimitiveProcessor`: deriva do `PrimitiveProcessor` upstream, normaliza topologia/índices e usa a memória guest.
- `DrawBridge`: emite `glDrawArrays` / `glDrawElements` a partir do `ProcessingResult`.
- `GlesVertexFetch`: staging e upload conservador de atributos.
- `GlesShaderTranslator`: valida e converte SPIR-V para GLSL ES 3.20.
- `GlesEdramCapabilities`: consulta os recursos do driver; não afirma equivalência completa ao eDRAM Xenos.

Esses componentes são bibliotecas/objetos auxiliares; ainda não formam um backend registrado no runtime.

## Bloqueio arquitetural identificado

O upstream não possui um `EGLGraphicsProvider` nem um provider GLES genérico. O provider é responsável por criar o contexto gráfico, a apresentação e o ciclo de vida do dispositivo. O probe EGL atual cria um contexto pbuffer diretamente, fora do ciclo de vida do runtime. Não se deve fingir que esse probe já fornece o contexto necessário ao jogo.

Antes de conectar o command processor ao runtime, implementar uma camada provider EGL/SDL que cumpra `rex::ui::GraphicsProvider` e `Presenter`, ou adaptar um provider já suportado pelo runtime sem reintroduzir dependência Vulkan. Essa escolha deve ser validada contra as interfaces reais do commit upstream e contra a forma como o aplicativo Linux cria sua janela/contexto.

## Sequência de implementação obrigatória

### Etapa A — provider/contexto
1. Mapear todas as funções puras de `GraphicsProvider`, `Presenter` e `GraphicsContext` no upstream.
2. Identificar a inicialização SDL/EGL usada pelo executável Linux e seu thread de UI.
3. Implementar provider EGL/GLES com modo headless e modo apresentação, garantindo que o contexto fique current no worker do command processor.
4. Implementar troca/apresentação sem KMS modeset próprio e sem assumir que pbuffer prova apresentação física.

Critério: runtime consegue inicializar e encerrar o provider GLES sem Vulkan; CI compila host e ARM64.

### Etapa B — command processor e recursos
1. Criar `GlesGraphicsSystem`, selecionando o provider GLES e retornando `GlesCommandProcessor`.
2. No `SetupContext`, chamar o setup base, garantir contexto GLES current, inicializar `GlesSharedMemory` e `GlesPrimitiveProcessor`.
3. No `ShutdownContext`, destruir objetos GL antes de liberar o contexto; chamar os shutdowns base na ordem correta.
4. Implementar `LoadShader` usando a análise de microcódigo e o tradutor Xenos upstream. A saída SPIR-V do tradutor upstream deve passar pelo `GlesShaderTranslator`; não assumir que um SPIR-V Vulkan é automaticamente válido em GLES.
5. Implementar cache de programas GLES por hash de microcódigo + modificações e vincular os atributos com base nos metadados Xenos.
6. Em `IssueDraw`, validar shaders, montar vertex input, aplicar estado Xenos, processar índices com `GlesPrimitiveProcessor` e emitir o draw via `DrawBridge`.
7. `IssueCopy` e `IssueSwap` precisam tratar resolves/cópias e frontbuffer; retornar sucesso fictício é proibido.

### Etapa C — testes de produção
- Teste unitário da seleção de backend e do ciclo de vida do contexto.
- Testes de limites/endian/índices e mapeamento de atributos.
- Fixtures de shader Xenos reais: análise, tradução, compilação GLSL ES e link de programa.
- Testes de estado raster/depth/blend e de erro explícito para recursos não suportados.
- Build completo do runtime em host e AArch64.
- Só depois: execução física no Mali-G31 quando o R36S estiver disponível.

## Limites de aceite

- Compilar os objetos GLES isolados não significa que o runtime usa o backend.
- Criar um `GlesCommandProcessor` que retorna `false` para todo draw não é uma implementação concluída.
- Não marcar shader como válido sem tradução, compilação e link reais.
- Não ignorar `IssueCopy` nem resolves para forçar o jogo a avançar.
- O backend só pode ser selecionado por uma opção explícita até que a cobertura seja suficiente.
- Não declarar o jogo jogável com base em CI ou em um triângulo de teste.

## Próxima unidade de trabalho

A primeira alteração de código deve ser o provider EGL/GLES, porque o runtime precisa de um contexto gerenciado e de um `GraphicsProvider` antes que o command processor possa ser instanciado com segurança. Em paralelo, preparar o `GlesCommandProcessor` para receber o contexto/provider e os componentes existentes, sem stubs de sucesso.

## Progresso do provider EGL (26/12/2026)

Foi adicionada a primeira implementa��o real do provider EGL/GLES em platform/r36s/gles/egl_provider.*:

- cria display EGL, priorizando EGL_MESA_platform_surfaceless quando dispon�vel e usando EGL_DEFAULT_DISPLAY como fallback;
- escolhe config pbuffer GLES 3 e exige contexto OpenGL ES 3.2;
- cria pbuffer 1x1 para o caminho headless e permite transferir o contexto para o worker com MakeCurrent / ClearCurrent;
- consulta e registra vers�o EGL, vers�o GLES e renderer reais;
- falha explicitamente quando with_presentation=true; n�o retorna Presenter ou ImmediateDrawer fict�cios.

O target r36s_gles_egl_provider foi inclu�do no CMake e no workflow de CI. Esta etapa fornece o contexto headless gerenciado que o futuro GlesCommandProcessor poder� tornar current em SetupContext. Ainda n�o est� conectado ao GraphicsSystem e n�o habilita apresenta��o SDL/EGL. A pr�xima etapa � validar o target em CI e ent�o implementar GlesGraphicsSystem + GlesCommandProcessor, mantendo a sele��o GLES expl�cita.
