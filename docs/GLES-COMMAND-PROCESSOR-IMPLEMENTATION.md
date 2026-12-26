# GLES Command Processor â€” integraÃ§Ã£o real

Data: 2026-12-26  
Branch: `r36s/gles-backend-architecture`  
Upstream fixado: `barbaruiva25/fc3-nx@fd4f80cce3f96b0114d3977679c3a046ba0fae0f`

## Objetivo

Implementar um backend GLES 3.2 que seja selecionÃ¡vel pelo runtime e receba os mesmos pacotes PM4/Xenos do backend Vulkan. O parser de comandos e a semÃ¢ntica Xenos permanecem no upstream; nÃ£o criar um segundo parser PM4.

## Contrato confirmado no upstream

`rex::graphics::GraphicsSystem` possui dois pontos de extensÃ£o obrigatÃ³rios:

- `CreateProvider(bool with_presentation)`
- `CreateCommandProcessor()`

O mÃ©todo `SetupGuestGpu` chama `CreateProvider(false)` se necessÃ¡rio, cria o command processor e chama `Initialize()`. Portanto, um backend GLES precisa de um provider vÃ¡lido mesmo no caminho headless. A criaÃ§Ã£o de um `GraphicsSystem` isolado nÃ£o Ã© suficiente.

`rex::graphics::CommandProcessor` exige a implementaÃ§Ã£o concreta de:

- `SetupContext()` e `ShutdownContext()`
- `IssueSwap(frontbuffer_ptr, width, height)`
- `LoadShader(shader_type, guest_address, host_address, dword_count)`
- `IssueDraw(primitive_type, index_count, index_buffer_info, major_mode_explicit)`
- `IssueCopy()`

O caminho original jÃ¡ processa `DRAW_INDX` e `DRAW_INDX_2`; o mÃ©todo virtual `IssueDraw` Ã© o ponto de entrada do backend. NÃ£o substituir o dispatcher.

## Recursos GLES existentes no port

- `GlesSharedMemory`: implementaÃ§Ã£o CPU-visible do contrato de invalidaÃ§Ã£o de memÃ³ria guest.
- `GlesPrimitiveProcessor`: deriva do `PrimitiveProcessor` upstream, normaliza topologia/Ã­ndices e usa a memÃ³ria guest.
- `DrawBridge`: emite `glDrawArrays` / `glDrawElements` a partir do `ProcessingResult`.
- `GlesVertexFetch`: staging e upload conservador de atributos.
- `GlesShaderTranslator`: valida e converte SPIR-V para GLSL ES 3.20.
- `GlesEdramCapabilities`: consulta os recursos do driver; nÃ£o afirma equivalÃªncia completa ao eDRAM Xenos.

Esses componentes sÃ£o bibliotecas/objetos auxiliares; ainda nÃ£o formam um backend registrado no runtime.

## Bloqueio arquitetural identificado

O upstream nÃ£o possui um `EGLGraphicsProvider` nem um provider GLES genÃ©rico. O provider Ã© responsÃ¡vel por criar o contexto grÃ¡fico, a apresentaÃ§Ã£o e o ciclo de vida do dispositivo. O probe EGL atual cria um contexto pbuffer diretamente, fora do ciclo de vida do runtime. NÃ£o se deve fingir que esse probe jÃ¡ fornece o contexto necessÃ¡rio ao jogo.

Antes de conectar o command processor ao runtime, implementar uma camada provider EGL/SDL que cumpra `rex::ui::GraphicsProvider` e `Presenter`, ou adaptar um provider jÃ¡ suportado pelo runtime sem reintroduzir dependÃªncia Vulkan. Essa escolha deve ser validada contra as interfaces reais do commit upstream e contra a forma como o aplicativo Linux cria sua janela/contexto.

## SequÃªncia de implementaÃ§Ã£o obrigatÃ³ria

### Etapa A â€” provider/contexto
1. Mapear todas as funÃ§Ãµes puras de `GraphicsProvider`, `Presenter` e `GraphicsContext` no upstream.
2. Identificar a inicializaÃ§Ã£o SDL/EGL usada pelo executÃ¡vel Linux e seu thread de UI.
3. Implementar provider EGL/GLES com modo headless e modo apresentaÃ§Ã£o, garantindo que o contexto fique current no worker do command processor.
4. Implementar troca/apresentaÃ§Ã£o sem KMS modeset prÃ³prio e sem assumir que pbuffer prova apresentaÃ§Ã£o fÃ­sica.

CritÃ©rio: runtime consegue inicializar e encerrar o provider GLES sem Vulkan; CI compila host e ARM64.

### Etapa B â€” command processor e recursos
1. Criar `GlesGraphicsSystem`, selecionando o provider GLES e retornando `GlesCommandProcessor`.
2. No `SetupContext`, chamar o setup base, garantir contexto GLES current, inicializar `GlesSharedMemory` e `GlesPrimitiveProcessor`.
3. No `ShutdownContext`, destruir objetos GL antes de liberar o contexto; chamar os shutdowns base na ordem correta.
4. Implementar `LoadShader` usando a anÃ¡lise de microcÃ³digo e o tradutor Xenos upstream. A saÃ­da SPIR-V do tradutor upstream deve passar pelo `GlesShaderTranslator`; nÃ£o assumir que um SPIR-V Vulkan Ã© automaticamente vÃ¡lido em GLES.
5. Implementar cache de programas GLES por hash de microcÃ³digo + modificaÃ§Ãµes e vincular os atributos com base nos metadados Xenos.
6. Em `IssueDraw`, validar shaders, montar vertex input, aplicar estado Xenos, processar Ã­ndices com `GlesPrimitiveProcessor` e emitir o draw via `DrawBridge`.
7. `IssueCopy` e `IssueSwap` precisam tratar resolves/cÃ³pias e frontbuffer; retornar sucesso fictÃ­cio Ã© proibido.

### Etapa C â€” testes de produÃ§Ã£o
- Teste unitÃ¡rio da seleÃ§Ã£o de backend e do ciclo de vida do contexto.
- Testes de limites/endian/Ã­ndices e mapeamento de atributos.
- Fixtures de shader Xenos reais: anÃ¡lise, traduÃ§Ã£o, compilaÃ§Ã£o GLSL ES e link de programa.
- Testes de estado raster/depth/blend e de erro explÃ­cito para recursos nÃ£o suportados.
- Build completo do runtime em host e AArch64.
- SÃ³ depois: execuÃ§Ã£o fÃ­sica no Mali-G31 quando o R36S estiver disponÃ­vel.

## Limites de aceite

- Compilar os objetos GLES isolados nÃ£o significa que o runtime usa o backend.
- Criar um `GlesCommandProcessor` que retorna `false` para todo draw nÃ£o Ã© uma implementaÃ§Ã£o concluÃ­da.
- NÃ£o marcar shader como vÃ¡lido sem traduÃ§Ã£o, compilaÃ§Ã£o e link reais.
- NÃ£o ignorar `IssueCopy` nem resolves para forÃ§ar o jogo a avanÃ§ar.
- O backend sÃ³ pode ser selecionado por uma opÃ§Ã£o explÃ­cita atÃ© que a cobertura seja suficiente.
- NÃ£o declarar o jogo jogÃ¡vel com base em CI ou em um triÃ¢ngulo de teste.

## PrÃ³xima unidade de trabalho

A primeira alteraÃ§Ã£o de cÃ³digo deve ser o provider EGL/GLES, porque o runtime precisa de um contexto gerenciado e de um `GraphicsProvider` antes que o command processor possa ser instanciado com seguranÃ§a. Em paralelo, preparar o `GlesCommandProcessor` para receber o contexto/provider e os componentes existentes, sem stubs de sucesso.

## Progresso do provider EGL (26/12/2026)

Foi adicionada a primeira implementação real do provider EGL/GLES em platform/r36s/gles/egl_provider.*:

- cria display EGL, priorizando EGL_MESA_platform_surfaceless quando disponível e usando EGL_DEFAULT_DISPLAY como fallback;
- escolhe config pbuffer GLES 3 e exige contexto OpenGL ES 3.2;
- cria pbuffer 1x1 para o caminho headless e permite transferir o contexto para o worker com MakeCurrent / ClearCurrent;
- consulta e registra versão EGL, versão GLES e renderer reais;
- falha explicitamente quando with_presentation=true; não retorna Presenter ou ImmediateDrawer fictícios.

O target r36s_gles_egl_provider foi incluído no CMake e no workflow de CI. Esta etapa fornece o contexto headless gerenciado que o futuro GlesCommandProcessor poderá tornar current em SetupContext. Ainda não está conectado ao GraphicsSystem e não habilita apresentação SDL/EGL. A próxima etapa é validar o target em CI e então implementar GlesGraphicsSystem + GlesCommandProcessor, mantendo a seleção GLES explícita.

## Integração inicial de IssueDraw (26/12/2026)

Commit do submódulo: `6967802410f62f36dc836f26a5f21bb853703da1`  
Commit do repositório principal que fixa o submódulo: `03f2b9b3aa3ed0adce8d7d710e83836fc9ecfcb9`.

A implementação GLES de `CommandProcessor::IssueDraw` agora:

1. Processa a primitiva uma única vez pelo `GlesPrimitiveProcessor` derivado do `PrimitiveProcessor` upstream.
2. Seleciona os objetos GL dos shaders ativos usando a mesma especialização de `SQ_PROGRAM_CNTL` usada em `LoadShader`.
3. Cria e mantém cache de programas GLES ligados, indexado pelo par de objetos vertex/pixel.
4. Inspeciona as interfaces do programa e recusa explicitamente entradas de vértice, SSBOs, UBOs e uniforms/samplers que ainda não tenham binding implementado.
5. Faz staging validado dos índices GuestDMA, HostConverted e HostBuiltinForAuto, preserva o estado de primitive restart e emite `glDrawArrays` ou `glDrawElements` quando o programa não exige recursos ainda ausentes.
6. Destrói programas ligados antes dos shaders e antes de liberar o contexto EGL.

### Limite desta etapa

Isto liga o caminho real de submissão GL ao método virtual `IssueDraw`, mas **não fecha ainda a renderização de Far Cry 3**. Os shaders Xenos normais podem exigir shared memory/SSBO, vertex fetch, constantes, texturas e estado raster que ainda não estão vinculados; nesses casos o método falha de forma explícita, em vez de enviar um draw inválido. `IssueCopy`, resolves/eDRAM, apresentação e execução física no Mali-G31 continuam pendentes.

O workflow ARM64 deve validar a compilação desta alteração antes de ela ser considerada aceita. Um build verde comprova compilação e link do plugin, não a correção visual nem gameplay.


## Contrato de vertex fetch Xenos para GLES (26/12/2026)

A inspeção do tradutor upstream `sdk/src/graphics/pipeline/shader/spirv_translator_fetch.cpp` confirmou que `SpirvShaderTranslator::ProcessVertexFetchInstruction` implementa `vfetch_full/vfetch_mini` calculando o endereço a partir dos fetch constants e lendo os dwords com `LoadUint32FromSharedMemory`. Portanto, a tradução atual não transforma os resultados dos fetches em atributos de entrada GLES; ela mantém a dependência de memória compartilhada no shader.

O helper `platform/r36s/gles/GlesVertexFetch` faz staging de buffers e configura atributos GLES, mas isso, isoladamente, não pode substituir os loads de shared memory emitidos pelo tradutor. Ligar esse helper ao VAO sem mudar a semântica do shader produziria entradas que o shader não consome.

### Primeira correção de segurança

No submódulo, branch `r36s/xenos-vertex-fetch-contract`, commit `04ee944463141f9f33c1a662651aa28e41bb2878`, a validação do programa passou a comparar os registradores de resultado de vertex fetch descobertos na análise Xenos com as locations efetivamente expostas em `GL_PROGRAM_INPUT`. Se o shader Xenos declara fetches mas o programa GLES não expõe atributos, o draw é recusado com diagnóstico explícito. Também são recusadas locations sem correspondência, arrays inesperados e mapeamentos incompletos.

Esta correção evita que um shader sem entradas GLES passe pelo caminho de desenho como se a geometria estivesse vinculada. Ela não implementa ainda o fetch via atributos e não remove a dependência de shared memory/SSBO.

### Próxima alteração de tradutor

O próximo passo funcional é adicionar um modo de tradução GLES no `SpirvShaderTranslator` que substitua cada resultado de vertex fetch por uma entrada `Input` explícita, com location estável derivada do registrador Xenos, e preservar a semântica de vfetch_full/vfetch_mini, offset, stride, índice, endian, formato e componentes. O lado CPU deverá decodificar os dados da memória guest para um layout de atributos que corresponda exatamente ao shader. Só depois dessa mudança o `GlesVertexFetch` poderá ser conectado ao VAO sem produzir um caminho paralelo que o shader não utiliza.

### Critério de teste

O teste não pode usar shaders GLSL/SPIR-V artificiais como substitutos de microcódigo Xenos. Deve carregar fixtures de microcódigo Xenos vertex/pixel, analisar os fetches, verificar as locations de entrada resultantes, preencher buffers com dados guest conhecidos, executar no contexto GLES e comparar pixels lidos do framebuffer com uma imagem/valor de referência. Até esse teste passar, não declarar atributos Xenos efetivamente vinculados nem desenho funcional.


## Tradução opt-in de vertex fetch por atributos (26/12/2026)

O submódulo `fc3-nx`, branch `r36s/xenos-vertex-fetch-contract`, agora preserva o endereço dword de cada `vfetch_full/vfetch_mini` em `ParsedVertexFetchInstruction` e em `Shader::VertexBinding::Attribute`. O tradutor SPIR-V tem um modo opt-in que cria uma entrada `float4` GLES distinta por instrução e, no caminho de tradução, substitui o fetch de shared memory pelo valor já decodificado dessa entrada.

A análise só marca um shader como candidato se todos os fetches ativos usarem diretamente `r0.x`, sem modificadores, e nenhum ALU anterior tiver alterado esse registrador. O modo permanece desativado no runtime até o buffer CPU decodificado ser produzido e ligado às mesmas locations; habilitá-lo antes disso faria o shader consumir atributos sem dados.

Também foi corrigido o erro de compilação anterior em `GlesCommandProcessor::LoadShader`: o tradutor SPIR-V agora é instanciado no escopo em que `TranslateAnalyzedShader` é chamado, com as mesmas features usadas para calcular a chave de modificação.

### Estado desta etapa

- Contrato de entrada SPIR-V por endereço de instrução: implementado, ainda opt-in.
- Prova conservadora de uso direto de `r0.x`: implementada para a análise linear de execs; casos condicionais antes do primeiro fetch são recusados.
- Decodificação CPU dos formatos Xenos e ligação ao `GlesVertexFetch`: pendentes.
- Fixture de microcódigo Xenos e teste de readback de framebuffer: pendentes.
- A CI deve recompilar o runtime com o novo ponteiro de submódulo antes de considerar esta etapa validada.


## CPU vertex-fetch decoding and IssueDraw binding (26/12/2026)

O submódulo `fc3-nx` foi avançado até o commit `277d85e6731dd8e1f22be74d4726e5420c5a5e22` na branch `r36s/xenos-vertex-fetch-contract`. A análise de shader também recusa o modo de atributos se qualquer instrução ALU ler `r0.x`, pois o índice de vértice recebido pelo shader será rebased pelo draw compactado. Isso evita alterar cálculos do shader que reutilizem esse registrador fora do fetch.

No port, `GlesVertexFetch` agora identifica entradas pelo endereço dword da instrução Xenos, copia o intervalo necessário da memória guest respeitando stride, offset, tamanho do fetch constant e endian, decodifica em CPU os formatos Xenos packed 8_8_8_8, 2_10_10_10, 10_11_11, 11_11_10, 16-bit normalizados/inteiros, half-float e formatos 32-bit inteiros/float, e produz um fluxo intercalado de `float4` para as locations GLES.

`GlesCommandProcessor::IssueDraw` seleciona a variante opt-in apenas quando a análise prova o contrato direto de `r0.x`, deriva o intervalo de vértices dos índices processados, rebasa os índices para o VBO compacto e chama `GlesVertexFetch::Upload/Bind` antes do draw. A validação do programa exige as entradas `float4` e locations esperadas.

Formatos com `exp_adjust` não nulo, arredondamento de índice e layouts fora do contrato continuam recusados. A decodificação CPU não substitui ainda os bindings de constantes, texturas/samplers e outros recursos do shader; o programa permanece sujeito a essas validações.

### Validação pendente
- A CI ARM64 deve compilar o ponteiro atualizado do submódulo e o novo caminho de IssueDraw.
- Ainda falta uma fixture de microcódigo Xenos real que prove análise, tradução, decodificação, atributos ativos e framebuffer readback com pixel esperado.
- Não declarar draw funcional ou jogo jogável antes desses testes e do teste físico no Mali-G31.


### Identidade estável das entradas GLES

A chave de cada atributo foi ajustada para `instruction_index`, não "dword index": o upstream percorre microcódigo em instruções de três dwords e `instr_offset` é o índice da instrução. Assim, o fixture de seis dwords tem a instrução `vfetch_full` no índice 1 (offset de palavra 3). O tradutor, o metadata analyzer, o command processor e o helper CPU usam agora a mesma chave sem ambiguidade.


## Decodificador CPU separado e testes (26/12/2026)

A lógica de conversão foi isolada em `vertex_fetch_decode.cpp/.h`, sem dependência de EGL, GLES, memória guest ou `RegisterFile`. O teste `tests/vertex_fetch_decode_test.cpp` cobre UNORM 8_8_8_8, UNORM 2_10_10_10, SNORM 16_16, half-float 16_16, float32, SNORM32 e uint32, além de rejeição de `exp_adjust`. O alvo foi incluído no CTest do bridge.

O target `rexgpu-xenos` agora compila também `platform/r36s/gles/vertex_fetch.cpp` e `vertex_fetch_decode.cpp`; assim, o `GlesCommandProcessor` do plugin e o bridge de host usam a mesma implementação CPU, em vez de depender de arquivos fora da lista de fontes do plugin.


### Fixture Xenos analisada pelo parser real

A fixture binária de seis dwords `platform/r36s/gles/fixtures/xenos_vertex_fetch_direct_r0x.ucode` agora tem uma rotina de teste opcional dentro do próprio plugin. Quando `REXGLUE_GLES_FIXTURE_TEST=ON`, o plugin exporta um símbolo C de teste que carrega a fixture, executa `SpirvShader::AnalyzeUcode` e confere binding, formato, stride, registrador de destino, endereço da instrução e operando absoluto `r0.x`. O runner externo carrega o plugin com `dlopen` e chama essa rotina, sem precisar exportar a API C++ interna do SDK.

A rotina é somente de teste e não é incluída nos builds normais. O workflow ARM64 será atualizado para executar esse teste no runner nativo.


### Full/mini fetch e exponent adjustment

A fixture de microcódigo agora contém `vfetch_full` seguido de `vfetch_mini`. O teste do parser exige que ambos sejam agrupados no mesmo fetch constant, mantendo índices de instrução distintos, offset de mini-fetch e operandos herdados do full-fetch. O tradutor emite um input float4 por resultado ativo, e o `GlesVertexFetch` resolve os dois offsets na mesma stream CPU-decodificada.

O decodificador também aplica `exp_adjust` via escala binária `2^n`, como o tradutor SPIR-V original. O teste de regressão cobre `exp_adjust=+1`; offsets negativos, arredondamento de índice e formatos não suportados continuam sendo rejeitados explicitamente.


### Verificação do SPIR-V produzido por full/mini

O fixture test agora também executa `SpirvShaderTranslator::TranslateAnalyzedShader` com `gles_vertex_fetch_attributes` habilitado. Ele percorre o módulo SPIR-V resultante e verifica que existem exatamente dois `OpVariable` de entrada com `Location 0` e `Location 1`. Isso fecha a verificação estática da cadeia microcódigo Xenos → metadados de fetch → entradas reais do shader GLES; não equivale ainda a um draw real nem a um framebuffer readback no Mali-G31.


A fixture foi refinada para escrever o resultado de `vfetch_full` em `r1` e o resultado de `vfetch_mini` em `r2`, preservando o índice comum `r0.x`. O teste do tradutor verifica que os dois resultados viram inputs GLES independentes (locations 0 e 1), e não apenas duas instruções sobrescrevendo o mesmo registrador.
