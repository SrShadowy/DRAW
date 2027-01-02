# 05 — Formatos de arquivo

| Formato | Abre | Salva |
|---|---|---|
| `.draw` (nativo) | sim | sim |
| `.sai2` | sim | sim, com perdas possíveis |
| `.psd` e `.psb` (Photoshop; o PSB é o de documento grande) | sim | sim, com perdas possíveis |
| `.pdf` | não | sim, pela exportação (imagem; uma página, ou uma por camada) |
| `.kra` (Krita) | sim | não |
| `.sai` (versão 1) | sim | não |
| PNG, JPG, BMP, PPM | sim (vira uma camada) | sim (imagem achatada, ou uma por camada) |

- O formato é reconhecido pelo conteúdo do arquivo, não só pela extensão.
- **Exportar Imagem** (F42a/F42b) abre um diálogo que lembra a última escolha: formato (PNG, JPEG,
  BMP), **fundo transparente** (só PNG: o papel fica de fora e o que não foi pintado sai
  transparente) e **imagem inteira** ou **camada por camada**. Sem a transparência, a imagem sai sobre a
  cor do papel do documento. Camada por camada grava um arquivo por camada numa pasta, com o nome
  `documento_Camada` (camada em pasta: `documento_Pasta - Camada`; nome repetido ganha o id da
  camada), escolhendo entre as visíveis, todas ou as selecionadas no painel (pasta selecionada leva o
  que está dentro). Cada arquivo é a camada sozinha como aparece: opacidade dela e das pastas acima
  e máscara aplicadas. Modo de mesclagem e recorte não saem. Pergunta antes de sobrescrever; arquivo
  que falha não para os outros. Vale também numa sala do Draw Coop (exporta a sua cópia).
  O mesmo diálogo grava **PSD** e **PSB** (com as camadas, no tamanho do documento, em 8 ou 16 bits: as
  cores são as mesmas) e **PDF** (página do tamanho do desenho ou A5, A4, A3 e Carta, com margem; camada por
  camada vira uma página por camada, de baixo para cima, num arquivo só), e escolhe tamanho (sempre
  na proporção), DPI, qualidade do JPEG, nome e pasta, com prévia. Exporta o desenho de quando o
  diálogo abriu, em segundo plano, com progresso e cancelar: cancelar mantém os arquivos já
  gravados e não deixa arquivo pela metade.
- No `.draw`, o alfa da máscara de camada é **quanto esconde** (0 = nada, 255 = tudo; sem ladrilho
  = tudo à mostra). Máscara desativada vai num apêndice opcional no fim do arquivo; um build antigo
  o ignora e a mostra ativa.
- Ao salvar em `.sai2`, o Linework é achatado, a máscara (da camada e da pasta) sai aplicada nos pixels, sem
  poder ser editada depois, e modos de mesclagem diferentes de Normal podem divergir. O programa avisa; para não perder nada, use `.draw`.
- Ao salvar em `.psd` ou `.psb` vão camadas, pastas (abertas ou fechadas), modos de mesclagem, opacidade,
  recorte, visibilidade, trava de transparência, máscaras, nomes Unicode, DPI, a imagem achatada e o
  contorno (como Traçado externo do Photoshop, que também é lido; borda suave vira dura). A Cor da Camada
  vai aplicada nos pixels. Não vão: o Linework (só os pixels), o modo Binário (vira Normal) e a cor do papel (onde não há pintura fica transparente). O programa avisa antes. Canvas com lado acima
  de 30000 px não cabe no PSD e é recusado, com a sugestão de usar o PSB.
- **Arquivo que pede demais**: todo tamanho lido do arquivo é conferido contra o que o arquivo contém antes
  de alocar. PSD: lados até 30000 px (PSB: até o maior canvas do DRAW, 100000), 1 a 56 canais, e só os canais que o DRAW usa são descomprimidos.
  Folha de uma cor só (máscara que esconde tudo, cor padrão do Krita) divide um ladrilho (`io/solid_fill`);
  cor padrão em folha maior que 32768 x 32768 px abre sem ela, com aviso. Sem memória, a abertura falha com
  mensagem em vez de derrubar o programa.
- Nos modos Adição, Sombra, Subexposição e Luz linear a opacidade do DRAW age antes do corte, como
  no SAI; no `.psd` ela vai (e é lida) como opacidade de preenchimento (`iOpa`), com a opacidade
  comum em 100%. Nos outros modos vai a opacidade comum.
- "Salvar" num documento aberto de um formato que o DRAW só lê (`.kra`, `.sai`, `.webp`) abre o
  "Salvar como": gravar `.draw` com o nome do original estragaria o arquivo.
- A gravação de `.draw`, `.sai2`, `.psd`, `.psb` e `.pdf` é atômica (`io/atomic_file.*`): escreve num temporário e só então
  substitui o original, guardando um `.bak`.
- Um `.draw` com ladrilhos ilegíveis abre assim mesmo; esses ladrilhos ficam em branco.
- Ao abrir `.kra` e `.psd`, um aviso lista pelo nome o que estava ilegível, e outro o que o DRAW não
  faz (camada vetorial, de ajuste ou de preenchimento, efeitos e estilos de camada). O resto abre.
- No `.kra`, "herdar alfa" vira camada de recorte (com várias camadas abaixo, elas entram numa pasta
  "Base do recorte", que não muda a imagem) e cores em luz linear (o padrão do Krita em 16 bits)
  são convertidas para sRGB; transparências suaves podem ficar um pouco mais escuras que no Krita.
- Um terceiro aviso lista o que abriu mas aparece diferente: camada ou pasta com modo de mesclagem que
  o DRAW não tem (abre como Normal).
- Pasta isolada e o modo da pasta vão e voltam no `.draw` e no `.psd`, e são lidos do `.kra`. No `.draw`
  vão num apêndice opcional: um build antigo abre a pasta como "passar através".

Detalhes binários em [`specs/03_SAI2_BINARY_FORMAT.md`](../specs/03_SAI2_BINARY_FORMAT.md) e
[`specs/04_SAI1_LEGACY_FORMAT.md`](../specs/04_SAI1_LEGACY_FORMAT.md).
