# Backend Xenos → OpenGL ES para R36S

## Escopo desta branch

Esta branch prepara a implementação de um backend OpenGL ES 3.2 para a Mali-G31 do R36S. O aparelho já foi medido anteriormente com:

- `GL_VERSION=OpenGL ES 3.2`
- `GL_RENDERER=Mali-G31`
- triângulo GLES simples apresentado em 640×480 sem erro GL.

Esse resultado valida o contexto GLES e o caminho de apresentação básico, **não** valida o emulador Xenos nem a tradução de shaders do jogo.

O usuário vai desconectar o R36S da rede para jogar. Portanto, esta etapa é exclusivamente GitHub/CI: não executar SSH, não tentar transferir artefatos e não depender de testes no aparelho enquanto ele estiver offline.

## Ponto de integração no código upstream

Submódulo fixado em `upstream/fc3-nx`:

- Repositório: [barbaruiva25/fc3-nx](https://github.com/barbaruiva25/fc3-nx)
- Commit: `fd4f80cce3f96b0114d3977679c3a046ba0fae0f`

O fluxo de desenho original é:

1. O dispatcher de pacotes Type-3 reconhece `DRAW_INDX_2`.
2. `ExecutePacketType3_DRAW_INDX_2()` encaminha os parâmetros ao caminho comum `ExecutePacketType3Draw()`.
3. O caminho comum atualiza/consulta o estado Xenos e delega o desenho ao método virtual `IssueDraw()`.
4. O renderer concreto prepara recursos, shaders e pipeline antes de emitir o draw.

A tradução PM4 isolada em `platform/r36s/pm4_gles_translation_test.cpp` é somente um teste de conformidade inicial. Ela não é o decoder de produção, não chama o `PrimitiveProcessor` real e seu receptor de comandos não é GLES. Não deve ser ligado ao jogo como se já fosse o backend.

**Integração desejada:** preservar o parser/dispatcher e o `PrimitiveProcessor` originais; implementar a implementação concreta de `IssueDraw()` no renderer GLES. Não manter um segundo parser PM4 paralelo.

## Arquitetura proposta

```text
PM4 ring / command stream
        |
        v
Original Type-3 dispatcher
        |
        v
ExecutePacketType3_DRAW_INDX_2
        |
        v
ExecutePacketType3Draw + original PrimitiveProcessor
        |
        v
GLES renderer IssueDraw
        |
        +--> Xenos primitive + index conversion
        +--> guest memory / vertex fetch translation
        +--> Xenos register state -> GLES state
        +--> Xenos shader microcode -> GLSL ES 3.20
        +--> Xenos textures/samplers -> GLES resources
        |
        v
glDrawArrays / glDrawElements
        |
        v
Mali-G31
```

### 1. Draw e primitivas

- Reutilizar a semântica do `PrimitiveProcessor` upstream para primitivas, strip/fan, restart e regras de índices.
- Converter índices DMA somente depois de validar endereço, tamanho, endian e limites na memória guest.
- Para AutoIndex, respeitar o índice inicial e a contagem calculados pelo caminho original.
- Mapear para `glDrawArrays`/ `glDrawElements` somente quando a semântica for equivalente; casos sem equivalência devem falhar explicitamente ou usar expansão CPU validada.
- Não inferir que o endereço DMA Xenos seja um offset GL direto.

### 2. Shaders Xenos → GLSL ES

O renderer Vulkan upstream já contém a infraestrutura de consumo de shaders Xenos. O backend GLES deve reutilizar a análise de microcódigo, metadados, controle de fluxo e representação intermediária existentes sempre que possível, criando um gerador de código GLSL ES específico.

O gerador precisa tratar, no mínimo:

- instruções ALU vetoriais e escalares;
- fluxo de controle, predicados, loops e branches;
- vertex fetch e texture fetch;
- constantes float/int/bool e regras de acesso fora dos limites;
- convenções de entrada/saída entre vertex e fragment shader;
- precisão e operações sem equivalente direto em GLSL ES;
- cache por hash do microcódigo + estado relevante.

Não usar XenosRecomp como se já gerasse GLSL: sua saída HLSL foi criada para outro pipeline e não resolve automaticamente as diferenças de GLSL ES. Xenia é uma referência técnica útil para o parser/translator de microcódigo; qualquer código reutilizado deve manter os avisos BSD e ser adaptado/testado contra o commit upstream real.

A primeira fatia deve traduzir shaders mínimos conhecidos (vertex passthrough + fragment color), compilar via driver GLES e comparar resultados. Depois ampliar a cobertura de instruções. Não compilar shaders durante o boot do jogo sem cache e sem medir o custo.

### 3. Estado Xenos → GLES

Criar um cache explícito de estado e converter apenas os estados suportados:

- viewport/scissor;
- culling/front-face;
- depth test/write/function;
- blend equations/factors;
- color masks;
- stencil;
- rasterização e multisampling.

O eDRAM do Xenos, render targets, resolves, tiled textures, formatos de textura e MSAA não são resolvidos por `IssueDraw()` sozinho. Devem ser modelados em uma camada própria. O GLES 3.2 da Mali oferece recursos modernos, mas não reproduz automaticamente o modelo de memória e renderização do Xenos.

### 4. Recursos e memória

- Definir uma abstração de memória guest com validação de intervalo antes de ler vértices, índices, constantes e texturas.
- Implementar vertex fetch Xenos em buffers/atributos GLES ou em um caminho de conversão CPU, com cache por declaração/layout.
- Implementar conversão de formatos e tiling de textura antes de criar `GL_TEXTURE_*`.
- Manter ownership e ciclo de vida de buffers, textures, programs e FBOs explícitos.
- Evitar cópias e alocações por draw; usar arenas/pools e cache.

## Sequência de implementação e critérios de aceite

1. **Descoberta de APIs e dependências:** mapear classes base, construtores, ownership, interfaces de shader, memória e pipeline no commit fixado. Resultado: documento de mapeamento e build que ainda compila.
2. **Renderer GLES mínimo:** criar contexto EGL/SDL já existente no runtime Linux e implementar clear/present e um draw de geometria fixa. Critério: CI compila ARM64; execução Mali fica pendente até o usuário reconectar.
3. **Ligação ao caminho original:** implementar a classe concreta de renderer e ligar `IssueDraw()` ao estado original, sem substituir `ExecutePacketType3_DRAW_INDX_2` ou duplicar o parser. Critério: teste unitário chama o mesmo código de produção.
4. **Vertex/index fetch:** implementar AutoIndex e DMA com dados guest de teste, endian e limites. Critério: imagens de referência e validação de GL errors.
5. **Shader translator:** implementar primeiro subconjunto Xenos→GLSL ES e ampliar instrução por instrução. Critério: shaders de fixtures passam análise, compilação GL e comparação de saída.
6. **Estado e recursos:** depth/blend/stencil, texturas, FBO/eDRAM e resolves. Critério: testes por recurso, sem alegar compatibilidade global.
7. **Validação física:** quando o R36S voltar à rede, instalar o artefato e executar o mesmo caminho de produção na Mali-G31. Registrar renderer, versão GLES, draws, shaders compilados, GL errors, captura de frame, FPS e RAM.

## Limites atuais

- Não existe ainda backend GLES de produção.
- Não existe ainda tradutor Xenos→GLSL ES integrado.
- O teste PM4 atual não exercita o `PrimitiveProcessor` original.
- A compilação ARM64 de um teste isolado não comprova que o runtime completo compile.
- O teste na Mali-G31 precisa ser repetido com o backend real; o teste de triângulo anterior é apenas prova de que GLES funciona no aparelho.
- Enquanto o dispositivo estiver offline, nenhuma execução física será alegada.

## Referências técnicas

- [fc3-nx, commit fixado](https://github.com/barbaruiva25/fc3-nx/tree/fd4f80cce3f96b0114d3977679c3a046ba0fae0f)
- [Xenia shader translator](https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/shader_translator.cc) — referência de arquitetura/instruções Xenos; revisar licença e dependências antes de portar código.
- [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) — gera HLSL para pipelines D3D12/Vulkan; não é tradutor GLSL ES pronto.

## Código inicial entregue na branch

O primeiro componente compilável em implementação é:

- `platform/r36s/gles/draw_bridge.h`
- `platform/r36s/gles/draw_bridge.cpp`
- `platform/r36s/gles/CMakeLists.txt`

Ele recebe o `PrimitiveProcessor` original e chama `Process()` para obter o `ProcessingResult` normalizado. Em seguida, converte a topologia suportada para GLES e emite `glDrawArrays` ou `glDrawElements`. O `IndexBufferProvider` é a interface obrigatória para resolver os handles/offsets do buffer de índices, incluindo DMA guest, buffers convertidos e buffers internos.

Para compilar o objeto contra os headers upstream:

```sh
git submodule update --init --recursive
sudo apt-get install libgles2-mesa-dev cmake ninja-build g++
cmake -S . -B build-gles -G Ninja -DR36S_BUILD_GLES_DRAW_BRIDGE=ON
cmake --build build-gles --target r36s_xenos_gles_draw
```

O workflow `.github/workflows/r36s-gles-draw-bridge.yml` repete essa compilação na CI.

**Limite importante:** este objeto já contém chamadas GLES reais e consome o resultado do `PrimitiveProcessor`, mas ainda não é uma implementação concreta completa de `CommandProcessor::IssueDraw`. Ainda faltam a classe GLES que instancia/configura o `PrimitiveProcessor`, a implementação de `IndexBufferProvider`, vertex fetch, binding do programa GLSL traduzido e o patch de registro do backend no loader/plugin. O workflow compila somente o objeto de integração, não o runtime inteiro nem o jogo.
