# Diagnóstico do R36S

O executável `r36s_probe` coleta informações de baixo nível para decidir qual caminho gráfico e de runtime pode ser usado no aparelho. Não inicia jogo, não altera drivers e não grava configuração.

## O que ele verifica

- uname, arquitetura e número de CPUs;
- RAM total e disponível reportada pelo kernel;
- HWCAP/NEON em AArch64;
- nós DRM (`/dev/dri/card0`, `renderD128`) e módulos Panfrost/Mali kbase;
- presença das bibliotecas SDL3 e Vulkan;
- versão anunciada pelo loader Vulkan e quantidade de dispositivos físicos que ele consegue enumerar;
- variáveis de sessão de vídeo relevantes ao SDL.

A existência de um loader Vulkan não basta: o teste tenta criar uma instância e enumerar dispositivos físicos. Ele não executa benchmark gráfico.

## Compilar

Em Linux x86_64 com toolchain cross instalada:

```sh
sudo apt-get install cmake ninja-build gcc-aarch64-linux-gnu g++-aarch64-linux-gnu
cmake -S . -B out/probe-r36s -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/r36s-linux-aarch64.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build out/probe-r36s
```

## Executar no R36S

Copie o executável AArch64 para o aparelho e rode-o por SSH ou por um shell de manutenção. O resultado é texto simples; compartilhe a saída integral para que o build seguinte use fatos do seu ArkOS, não suposições de outra distribuição.

O binário só lê informações do sistema. Para copiar pelo cartão SD, coloque-o temporariamente em uma pasta acessível e remova-o após a coleta.
