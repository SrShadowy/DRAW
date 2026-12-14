# 05 — Formatos de arquivo

| Formato | Abre | Salva |
|---|---|---|
| `.draw` (nativo) | sim | sim |
| `.sai2` | sim | sim, com perdas possíveis |
| `.psd` (Photoshop, versão 1) | sim | sim, com perdas possíveis |
| `.kra` (Krita) | sim | não |
| `.sai` (versão 1) | sim | não |
| PNG, JPG, BMP, PPM | sim (vira uma camada) | sim (imagem achatada) |

- O formato é reconhecido pelo conteúdo do arquivo, não só pela extensão.
- No `.draw`, o alfa da máscara de camada é **quanto esconde** (0 = nada, 255 = tudo; sem ladrilho
  = tudo à mostra).
- Ao salvar em `.sai2`, o Linework é achatado, máscaras de camada não vão junto e modos de
  mesclagem diferentes de Normal podem divergir. O programa avisa; para não perder nada, use `.draw`.
- Ao salvar em `.psd` vão camadas, pastas (abertas ou fechadas), modos de mesclagem, opacidade,
  recorte, visibilidade, trava de transparência, máscaras, nomes Unicode, DPI e a imagem achatada.
  Não vão: o Linework (só os pixels), o modo Binário (vira Normal), o efeito Cor da Camada e a cor
  do papel (onde não há pintura fica transparente). O programa avisa antes. Canvas com lado acima
  de 30000 px não cabe no PSD (seria PSB) e é recusado.
- Nos modos Adição, Sombra, Subexposição e Luz linear a opacidade do DRAW age antes do corte, como
  no SAI; no `.psd` ela vai (e é lida) como opacidade de preenchimento (`iOpa`), com a opacidade
  comum em 100%. Nos outros modos vai a opacidade comum.
- "Salvar" num documento aberto de um formato que o DRAW só lê (`.kra`, `.sai`, `.webp`) abre o
  "Salvar como": gravar `.draw` com o nome do original estragaria o arquivo.
- A gravação de `.draw`, `.sai2` e `.psd` é atômica (`io/atomic_file.*`): escreve num temporário e só então
  substitui o original, guardando um `.bak`.
- Um `.draw` com ladrilhos ilegíveis abre assim mesmo; esses ladrilhos ficam em branco.

Detalhes binários em [`specs/03_SAI2_BINARY_FORMAT.md`](../specs/03_SAI2_BINARY_FORMAT.md) e
[`specs/04_SAI1_LEGACY_FORMAT.md`](../specs/04_SAI1_LEGACY_FORMAT.md).
