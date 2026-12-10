# SPEC-005: Pincéis do Photoshop (`.abr`) — leitura de pontas amostradas

## 1. Origem e licença

Esta spec foi escrita a partir da leitura de dois leitores livres, a pedido do usuário (2026-12-07):

- Krita, `libs/brush/kis_abr_brush_collection.cpp` (GPL-2.0-or-later);
- GIMP, `app/core/gimpbrush-load.c` (GPL-3.0-or-later), que descende do `abr2gbr` (2001).

Os dois são compatíveis com a GPLv3 do projeto. Nenhum trecho foi copiado: o leitor do DRAW
(`Program/src/io/abr_reader.cpp`) foi escrito a partir desta descrição, com checagem de limites em
toda leitura (os dois leitores de referência confiam no arquivo em pontos onde o DRAW não confia).
Nenhum arquivo `.abr` real foi usado: os vetores de teste são sintetizados pelo próprio teste
segundo esta spec. Onde as referências divergem, a escolha está marcada como **[não verificado]**.

## 2. Convenções

- Todo inteiro do contêiner é **big-endian** (convenção PSD).
- `u8/u16/u32` sem sinal, `i16/i32` com sinal.
- O valor de um pixel da ponta é **cobertura de tinta**: 0 = nada, 255 = tinta total. É exatamente a
  máscara de 8 bits do `BrushTip` (sem inversão).

## 3. Cabeçalho

| Campo | Tipo | Significado |
|---|---|---|
| `version` | u16 | 1, 2, 6 ou 10 |
| `count` / `subversion` | u16 | v1/v2: número de registros. v6/v10: subversão (1 ou 2) |

Qualquer outra combinação é recusada com mensagem ("versão X subversão Y não suportada").
A versão 10 tem o mesmo layout da 6 (assim no GIMP; o Krita não a aceita).

## 4. Versões 1 e 2 — registros sequenciais

`count` registros seguidos, cada um:

| Campo | Tipo | Nota |
|---|---|---|
| `type` | u16 | 1 = computado (elipse paramétrica), 2 = amostrado |
| `size` | u32 | bytes do corpo a seguir |
| corpo | `size` bytes | |

O próximo registro começa **sempre** em `início do corpo + size`, consumido ou não (o Krita confia no
consumo exato; o DRAW não). Tipo 1 é contado e pulado; tipo desconhecido é contado como inválido.

Corpo do amostrado:

| Campo | Tipo | Nota |
|---|---|---|
| `misc` | u32 | ignorado |
| `spacing` | u16 | espaçamento em % do diâmetro; 0 = espaçamento desligado no Photoshop |
| `name` | UCS-2 | **só na v2**: u32 `n` unidades + `n` × u16 BE, com o NUL final incluído em `n` |
| `antialias` | u8 | ignorado |
| bounds curtos | 4 × i16 | redundantes, ignorados |
| amostra | §6 | |

## 5. Versões 6 e 10 — seções `8BIM`

Depois do cabeçalho vem uma sequência de seções `"8BIM"` + chave de 4 ASCII + `u32 tamanho` +
corpo. Só a chave `samp` interessa; as outras (`desc`, `patt`, `phry`) são puladas pelo tamanho.
Assinatura diferente de `"8BIM"` antes de achar `samp` = arquivo recusado.

Corpo de `samp`: amostras até o fim da seção, cada uma:

| Campo | Tipo | Nota |
|---|---|---|
| `sample_size` | u32 | bytes da amostra; o próximo começa em `depois deste campo + sample_size` arredondado para cima a múltiplo de 4 |
| chave | 37 bytes | u8 comprimento (36) + UUID ASCII; ignorada |
| preâmbulo | 10 bytes (subversão 1) ou 264 bytes (subversão 2) | ignorado |
| amostra | §6 | |

A v6 não traz nome nem espaçamento na amostra: eles vivem no descritor `desc` (Action Descriptor da
Adobe), **não lido nesta versão** — o nome vira `"<arquivo> NNN"` e o espaçamento, 25%.

## 6. Amostra (comum)

| Campo | Tipo | Nota |
|---|---|---|
| `top, left, bottom, right` | 4 × i32 | largura = right − left; altura = bottom − top |
| `depth` | u16 | bits por pixel: 8 ou 16 |
| `compression` | u8 | 0 = cru, 1 = PackBits |
| dados | | |

- Largura e altura em `1..kAbrMaxTipDimensionPx` (8192); fora disso a ponta é inválida.
- **Cru**: `largura × altura × (depth/8)` bytes, linha a linha.
- **PackBits** (só com `depth` 8): `altura` × u16 com o tamanho comprimido de cada linha, depois as
  linhas. Byte de controle `n` com sinal: `0..127` copia `n+1` bytes literais; `−1..−127` repete o
  byte seguinte `1−n` vezes; `−128` não faz nada. Cada linha precisa produzir **exatamente**
  `largura` bytes consumindo **exatamente** o tamanho declarado; senão a ponta é inválida (nunca se
  escreve fora da linha).
- **16 bits**: cada pixel é um u16 **little-endian** [não verificado — é a leitura do GIMP; o Krita
  lê só o primeiro byte], convertido para 8 bits por `(v × 255 + 32767) / 65535`.

## 7. Robustez

- Arquivo acima de 256 MiB é recusado antes de ler. No máximo 4096 pontas por arquivo.
- Toda leitura é limitada ao registro/amostra atual: um registro que declara mais bytes do que o
  arquivo tem encerra a leitura com as pontas já obtidas e uma mensagem de arquivo truncado.
- Ponta inválida é pulada e contada; o arquivo só é recusado se não sobrar nenhuma ponta.

## 8. Mapeamento para o DRAW

| ABR | Preset do DRAW |
|---|---|
| máscara | PNG em tons de cinza (`cinza = 255 − cobertura`) em `<pasta dos pincéis>/tips/`, referenciado por `tip_image_path` |
| nome (v2) | `name`; sem nome → `"<arquivo> NNN"` (índice de 1, três dígitos) |
| maior lado da ponta | `size` (limitado a 1..5000 px) |
| `spacing` % (v1/v2, ≠ 0) | `spacing = %/100`, limitado a 1..200% ; senão 25% |
| — | categoria `"Custom"`, modo `Color`, demais parâmetros no padrão |

O PNG volta pelo mesmo caminho de qualquer ponta importada (`BrushTipFromImageFile`, teto de 512 px),
então a ponta de até 512 px recarregada é **idêntica byte a byte** à máscara lida.

**Fora do escopo** (declarado): pincéis computados (tipo 1); o descritor `desc` (nome, espaçamento,
dinâmicas de forma/dispersão/textura da v6); padrões `patt`; exportar `.abr`.

## 9. Critério de aceite

Vetores sintetizados em `Program/tests/test_abr_reader.cpp`:

1. v1 cru 8 bits, v2 com nome UCS-2 e PackBits, v6 subversão 1 crua, v6 subversão 2 com PackBits,
   v10, v6 16 bits → máscara **byte a byte** igual à gerada; nome e espaçamento conferem.
2. Registro computado é pulado e contado; o amostrado seguinte é lido.
3. Toda truncagem de um arquivo válido (cada prefixo de 0 a N−1 bytes) termina sem crash e nunca
   devolve ponta com tamanho de máscara diferente de largura × altura.
4. Versão desconhecida, `8BIM` corrompido, PackBits que transborda a linha → recusados com mensagem.

E em `Program/tests/test_abr_import.cpp`: a importação grava os PNGs, cria os presets com os campos
do §8, e a ponta recarregada do PNG é idêntica à máscara.
