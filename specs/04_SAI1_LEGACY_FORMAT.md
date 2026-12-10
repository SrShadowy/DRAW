# SPEC-004: Especificação do Formato Legado .SAI (Versão 1.0)

## 1. Visão Geral
O formato `.sai` (versão 1) é baseado na especificação de contêineres TIFF com extensões proprietárias para gerenciar camadas, grupos de máscara e dados de caneta vetorial.

---

## 2. Cabeçalho TIFF Legado (Header de 8 Bytes)

Validação do formato:

| Offset | Tamanho | Valor | Significado |
|---|---|---|---|
| `0x00` | 2 bytes | `0x4949` (`'II'`) | Intel Little-Endian Byte Order |
| `0x02` | 2 bytes | `0x002A` (42) | Assinatura padrão TIFF (Magic Number 42) |
| `0x04` | 4 bytes | `uint32_t` | Offset do primeiro Image File Directory (IFD) |

---

## 3. Tags TIFF Customizadas do `.sai`

O parser percorre os diretórios de tags TIFF (estruturas de 12 bytes: `[TagID: 2B] [Type: 2B] [Count: 4B] [Value/Offset: 4B]`):

1. **Tag 305 (`0x0131` - Software Tag)**:
   - String ASCII de validação obrigatória: `"PaintTool SAI 1.0"` (18 bytes incluindo terminação nula).
2. **Tag Custom 37724 / 0x935C (Canvas Metadata)**:
   - Resolução em DPI, largura e altura do canvas.
3. **Tag Custom 37725 (Layer Tree Structure)**:
   - Árvore de camadas em formato serializado com flags de opacidade e modos de mesclagem.
4. **Tag Custom 37726 (Layer Pixel Data Streams)**:
   - Imagens de cada camada comprimidas individualmente por algoritmos de deflação (zlib) ou RLE por planos de cores.

---

## 4. Pipeline de Retrocompatibilidade no DRAW
1. O leitor verifica os 2 primeiros bytes:
   - Se `0x4949` (`'II'`): Direciona para o parser [`Sai1Reader`](../Program/src/io/sai1_reader.hpp).
   - Se `"SAI-"`: Direciona para o parser [`Sai2Reader`](../Program/src/io/sai2_reader.hpp).
2. As camadas do `.sai` são convertidas diretamente para a grade de ladrilhos esparsos $256 \times 256$ do DRAW.
