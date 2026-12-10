# SPEC-003: Especificação Binária do Formato de Arquivo .SAI2

## 1. Visão Geral
O formato `.sai2` é um contêiner estruturado em blocos (chunks) com compressão por fluxo `zlib 1.2.7`, permitindo carregamento rápido e recuperação parcial de dados em arquivos corrompidos.

---

## 2. Cabeçalho Primário (Header de 64 Bytes)

Todo arquivo `.sai2` inicia com um cabeçalho fixo de 64 bytes (`0x40`):

| Offset | Tamanho | Tipo | Campo / Descrição | Valor Esperado |
|---|---|---|---|---|
| `0x00` | 16 bytes | ASCII | Magic Header | `"SAI-CANVAS-TYPE0"` ou `"SAI-CANVAS-REV00"` |
| `0x10` | 1 byte | uint8 | Color Mode Flag | `0` (RGB Padrão) |
| `0x11` | 1 byte | uint8 | Bit Depth Flag | `0` (8 bits por canal) ou `1` (16 bits) |
| `0x12` | 1 byte | uint8 | Unit Type | `0` = Pixels, `1` = Polegadas, `2` = Centímetros, `3` = Milímetros |
| `0x13` | 1 byte | uint8 | Resolution Unit | `0` = DPI, `1` = DPCM |
| `0x14` | 4 bytes | uint32 | Canvas Width | Largura em pixels ($1 \le W \le 100.000$) |
| `0x18` | 4 bytes | uint32 | Canvas Height | Altura em pixels ($1 \le H \le 100.000$) |
| `0x1C` | 4 bytes | uint32 | Resolution | DPI escalado (padrão: 72, 300, 350, 600) |
| `0x20` | 16 bytes | bytes | Reserved Chunk 1 | Metadados internos e alinhamento |
| `0x30` | 16 bytes | bytes | Reserved Chunk 2 | Flags de checksum e expansão futura |

---

## 3. Tabela de Chunks FourCC (blocos do `.sai2`)

Após o cabeçalho de 64 bytes, o arquivo contém uma sequência de chunks de 16 bytes:
`[FourCC (4 bytes, Big-Endian)] [Payload Offset (8 bytes, Little-Endian)] [Payload Size (4 bytes)]`

Identificadores FourCC do formato:

| FourCC | Código Hex | Descrição e Conteúdo |
|---|---|---|
| `'intg'` | `0x696e6667` | **Integrity**: Hash CRC32/SHA e assinatura de integridade |
| `'thum'` | `0x7468756d` | **Thumbnail**: Imagem de miniatura (preview JPEG/PNG embutido) |
| `'layr'` | `0x6c617972` | **Layer**: Metadados da camada (nome UTF-16, visibilidade, opacidade, blend mode, clipping) |
| `'fpix'` | `0x66706978` | **Full Pixels**: Dados rasterizados dos ladrilhos da camada compactados em zlib |
| `'mpix'` | `0x6d706978` | **Mask Pixels**: Canal de máscara da camada (8-bit grayscale por tile) |
| `'mask'` | `0x6d61736b` | **Mask Info**: Configurações de máscara vinculada / desvinculada |
| `'hist'` | `0x68697374` | **History**: Marcador de versão e estado de histórico |
| `'symm'` | `0x73796d6d` | **Symmetry**: Régua de simetria (eixo central, rotação, número de divisões) |
| `'pers'` | `0x70657273` | **Perspective**: Réguas de perspectiva (1, 2 ou 3 pontos de fuga) |
| `'grid'` | `0x67726964` | **Grid**: Configurações de grade auxiliar (tamanho de célula, cor, opacidade) |

---

## 4. Estrutura do Bloco de Ladrilhos `'fpix'`
Cada chunk `'fpix'` armazena os ladrilhos não-vazios da respectiva camada:
1. `uint32_t NumTiles`: Quantidade de blocos gravados.
2. Para cada ladrilho:
   - `int32_t TileX`: Índice de coluna do ladrilho.
   - `int32_t TileY`: Índice de linha do ladrilho.
   - `uint32_t CompressedSize`: Tamanho do fluxo comprimido (máximo verificado: $0x80000 = 512\text{ KB}$).
   - `uint8_t CompressedData[]`: Payload bruto comprimido via standard zlib (`inflate`).
   - Dados descomprimidos: exatamente $256 \times 256 \times 4$ bytes RGBA.
