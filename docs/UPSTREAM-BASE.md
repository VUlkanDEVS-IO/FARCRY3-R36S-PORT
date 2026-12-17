# Base técnica upstream

A base de recompilação é o repositório público [barbaruiva25/fc3-nx](https://github.com/barbaruiva25/fc3-nx).

Este projeto a referencia como submódulo em `upstream/fc3-nx`, fixado no commit:

`fd4f80cce3f96b0114d3977679c3a046ba0fae0f` — `Boot estavel 180s com audio perfeito (fc3_073)`, 15 de outubro de 2026.

## O que essa referência realmente demonstra

Os registros upstream informam que:
- o XEX foi recompilado em C++;
- o executável host foi compilado;
- o boot avançou e permaneceu estável durante um teste de 180 segundos;
- o áudio foi medido sem silêncio naquele teste;
- a captura de vídeo ainda estava sendo investigada no registro.

Isso **não comprova gameplay completo**, renderer funcional, nem compatibilidade com Linux ARM64/R36S. A base upstream foi construída para PC e Nintendo Switch; o commit fixado é apenas a referência técnica de partida.

## Como obter a base

```sh
git submodule update --init --recursive
```

Não altere o commit do submódulo sem registrar a nova revisão e revisar as mudanças. A licença GPL-3.0 e o arquivo `THIRD_PARTY_NOTICES.md` da base ficam dentro do submódulo.

## Dados do jogo

Os dados do jogo nunca entram neste repositório ou no submódulo. Para desenvolvimento local, use apenas uma cópia que você tenha direito de usar e mantenha XEX, imagens de disco, dados extraídos, caches e código gerado fora de commits públicos.
