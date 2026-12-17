# farcry3/ — runtime e dados locais

Esta pasta acompanha `farcry3.sh` e deve ficar ao lado dele em
`/roms/ports/`.

## Estrutura esperada

```
/roms/ports/
├── farcry3.sh
└── farcry3/
    ├── runtime/
    │   └── farcry3          # executável Linux AArch64 (ainda em desenvolvimento)
    ├── game/
    │   ├── default.xex      # fornecido pelo usuário a partir da cópia legítima
    │   └── ...              # dados originais do jogo, sem redistribuição
    ├── config/
    │   └── r36s.ini
    └── README.md
```

O launcher não baixa nem distribui o jogo. Copie os arquivos de sua própria
cópia legal do Far Cry 3 para `game/`. Não publique XEX, ISO, STFS/FAT,
assets ou código gerado proprietário.

## Contrato do runtime

O executável ARM64 será iniciado com:

```sh
farcry3 --game-dir <diretório> --config <arquivo> --log <arquivo>
```

O runtime deve abrir SDL3/KMSDRM, criar contexto OpenGL ES e inicializar a
camada de compatibilidade Xbox 360/Xenos antes de carregar o título. SDL3/GLES
já foi validado no hardware R36S; a camada de jogo ainda não está pronta.

## Status honesto

- Launcher ArkOS e validação de pré-requisitos: implementados.
- Runtime Linux ARM64 de Far Cry 3: pendente.
- Conversão/compatibilidade do XEX e runtime Xbox 360: pendente.
- Renderização Xenos, áudio, input e gameplay: pendentes.
