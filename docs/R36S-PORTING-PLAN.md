# Plano de porting: fc3-nx → Linux ARM64 / R36S

## 1. O que será reaproveitado

A recompilação estática PowerPC→C++ e a implementação de serviços Xbox 360 do fc3-nx são o núcleo do projeto. Não vamos reimplementar o jogo nem começar por uma interface gráfica fictícia.

O SDK upstream já contém caminhos de plataforma Linux/POSIX e uma configuração `linux-arm64`. Isso reduz o trabalho de portar kernel/runtime, mas não elimina diferenças de driver, superfície gráfica, memória e integração com o launcher do ArkOS.

## 2. O que precisa mudar em relação ao Switch

- Horizon/libnx, NRO, serviços de áudio e entrada do Switch não serão usados no R36S.
- A aplicação de destino é Linux AArch64 ELF, iniciada pelo sistema de ports do ArkOS.
- O runtime desktop usa SDL3 nos caminhos Linux do SDK; a presença e versão de SDL3 no ArkOS precisam ser verificadas. Não presumir SDL2 como ABI compatível.
- O renderer Xenos da base usa Vulkan no Linux. O R36S pode não expor um driver Vulkan utilizável na instalação atual; o diagnóstico do aparelho deve preceder qualquer decisão.
- O renderer nativo `app/src/me` permanece desativado: a própria documentação upstream alerta que hooks herdados de outros jogos usam endereços D3D que não são válidos para Far Cry 3.

## 3. GPU Mali-G31: decisão por evidência

O primeiro alvo é consultar o loader Vulkan e enumerar dispositivos físicos no próprio aparelho. A simples existência de `libvulkan.so` não prova que haja um ICD funcional.

Possíveis resultados:
- Vulkan funcional: validar extensões e recursos realmente usados pelo renderer Xenos antes de escolher essa rota.
- Loader presente, zero dispositivos ou falha ao criar instância: investigar ICD/kernel/driver; não tratar isso como sucesso.
- Sem Vulkan: a base atual não possui um backend GLES pronto para substituir automaticamente o Xenos Vulkan. Será necessário desenvolver/adaptar um renderer compatível ou alterar a pilha de drivers/OS. Isso é um bloqueio técnico, não algo que se resolva trocando uma flag.

Nenhuma hipótese assume que PanVK esteja ativo no ArkOS instalado. PanVK no Mali-G31 pode ser experimental e depende da pilha de kernel/usuário e da distribuição.

## 4. Memória e CPU

O RK3326 possui quatro Cortex-A35 e o aparelho informado tem 1 GB de RAM. O codegen e a compilação das centenas de milhares de linhas geradas devem ocorrer em máquina host/CI, nunca como requisito do processo de instalação no R36S.

A execução no handheld será limitada por:
- memória residente do runtime, texturas, buffers Xenos e dados do mundo;
- throughput de CPU do Cortex-A35;
- capacidade real do driver GPU e custo de sincronização;
- streaming e descompressão dos arquivos do jogo.

A resolução inicial de investigação será baixa e ajustável; qualquer meta de FPS só será definida depois de telemetria de CPU/GPU/memória e medição de frames reais.

## 5. Sequência de trabalho

1. Diagnosticar o sistema real do R36S: arquitetura, RAM, módulos DRM, SDL3, Vulkan loader e dispositivos Vulkan.
2. Congelar ABI e sysroot exatos do ArkOS instalado.
3. Separar geração de código host (x86_64) da compilação do runtime target (AArch64); o gerador não pode ser executado como binário ARM durante cross-build no PC.
4. Produzir um build Linux ARM64 mínimo e resolver dependências de runtime/SDL3.
5. Fazer o Xenos GPU emulation backend funcionar na pilha gráfica confirmada.
6. Testar o boot com os dados locais do usuário, primeiro sem prometer vídeo ou gameplay.
7. Instrumentar memória, áudio, carregamento de mundo, apresentação e entrada.
8. Só então gerar pacote para EmulationStation/ports.

## 6. Critérios de avanço

Cada etapa precisa de evidência reproduzível: logs, códigos de saída, arquitetura ELF, lista de bibliotecas, resultado de criação de dispositivo Vulkan, consumo de RAM e capturas de execução. Uma tela de teste isolada não conta como port do jogo.
