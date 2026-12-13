# 05 — Formatos de arquivo

| Formato | Abre | Salva |
|---|---|---|
| `.draw` (nativo) | sim | sim |
| `.sai2` | sim | sim, com perdas possíveis |
| `.sai` (versão 1) | sim | não |
| PNG, JPG, BMP, PPM | sim (vira uma camada) | sim (imagem achatada) |

- O formato é reconhecido pelo conteúdo do arquivo, não só pela extensão.
- No `.draw`, o alfa da máscara de camada é **quanto esconde** (0 = nada, 255 = tudo; sem ladrilho
  = tudo à mostra).
- Ao salvar em `.sai2`, o Linework é achatado, máscaras de camada não vão junto e modos de
  mesclagem diferentes de Normal podem divergir. O programa avisa; para não perder nada, use `.draw`.
- A gravação de `.draw` e `.sai2` é atômica (`io/atomic_file.*`): escreve num temporário e só então
  substitui o original, guardando um `.bak`.
- Um `.draw` com ladrilhos ilegíveis abre assim mesmo; esses ladrilhos ficam em branco.

Detalhes binários em [`specs/03_SAI2_BINARY_FORMAT.md`](../specs/03_SAI2_BINARY_FORMAT.md) e
[`specs/04_SAI1_LEGACY_FORMAT.md`](../specs/04_SAI1_LEGACY_FORMAT.md).
