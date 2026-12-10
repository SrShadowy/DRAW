# SPEC-006: Pincéis do GIMP e do Krita (`.gbr`, `.gih`, `.kpp`)

## 1. Origem e licença

Escrita em 2026-12-07 a partir da leitura de código livre, a pedido do usuário:

- GIMP `app/core/gimpbrush-load.c` e `gimpbrushpipe-load.c` (GPL-3.0-or-later);
- Krita `libs/brush/kis_gbr_brush.cpp`, `kis_auto_brush_factory.cpp`,
  `kis_predefined_brush_factory.cpp` e `libs/image/brushengine/kis_paintop_preset.cpp`
  (GPL-2.0-or-later).

Compatíveis com a GPLv3 do projeto; nenhum trecho copiado. Vetores de teste sintetizados; **validado
em 2026-12-07 com um `.bundle` real do Krita feito pelo usuário** (8 presets no formato 2.2, 1 `.gbr`
e 2 `.gih`): os 8 presets entram, as 3 pontas conferidas a olho. Os achados dele estão no §7.

## 2. `.gbr` — uma ponta

Inteiros u32 **big-endian**.

| Campo | v1 | v2 | Nota |
|---|---|---|---|
| `header_size` | ✓ | ✓ | bytes do cabeçalho, nome incluído |
| `version` | 1 | 2 | 3 (CinePaint, float16) é recusada |
| `width`, `height` | ✓ | ✓ | `1..8192` |
| `bytes` | ✓ | ✓ | 1 = cobertura (255 = tinta total); 4 = RGBA |
| `magic` | — | `"GIMP"` | assinatura obrigatória na v2 |
| `spacing` | — | ✓ | % do diâmetro, `0..1000` (acima, recusa como o Krita); v1 = 25% |
| nome | `header_size − 20` | `header_size − 28` | até o NUL; v2 UTF-8, v1 Latin-1 (como o Krita); no máximo 256 bytes |

Depois do cabeçalho: `width × height × bytes` bytes de pixels, linha a linha.

## 3. `.gih` — pincel animado (pipe)

1. Linha de texto (até `\n`): nome do pincel.
2. Linha de texto: `<quadros> <parâmetros>` (o número de quadros é o inteiro inicial, `1..4096`;
   os parâmetros de seleção não são lidos).
3. `quadros` arquivos `.gbr` em sequência (§2).

Desde a F17 o DRAW tem ponta animada: entram **todos os quadros** (até 32), um PNG por quadro,
sorteados por carimbo (os parâmetros de seleção do GIMP, como `sel0:random`, não são lidos: é
sempre sorteio).

- Arquivo que termina **exatamente** na fronteira de um quadro, com menos quadros do que declara, é
  aceito com aviso (o `fairy-dust.gih` do Krita declara 4 e traz 1). Terminar no meio de um quadro é
  erro daquele quadro.
- Nome `GIMP Brush Pipe` é o padrão do GIMP para todo `.gih` novo: tratado como sem nome (vale o nome
  do arquivo).

## 4. `.kpp` — preset do Krita

Um PNG (a miniatura) com dois textos `tEXt`/`zTXt`:

- `version`: `2.2` (Krita 2–4) ou `5.0` (Krita 5);
- `preset`: XML do preset.

XML (só o que o DRAW lê). O atributo `name` vem com `_` no lugar dos espaços
(`v)_Sketching-1_Chrome_Thin`); o DRAW mostra com espaços, como o nome do arquivo e a lista do Krita.

```xml
<Preset paintopid="paintbrush" name="Nome do preset" embedded_resources="1">
  <resources>                                   <!-- só no 5.0 -->
    <resource type="brushes" filename="ponta.gbr" md5sum="..." name="..."><![CDATA[base64]]></resource>
  </resources>
  <param name="brush_definition" type="string"><![CDATA[<Brush .../>]]></param>
  ...
</Preset>
```

`brush_definition` é outro XML, com o elemento `Brush`:

| `type` | Ponta | Atributos lidos |
|---|---|---|
| `auto_brush` | paramétrica → ponta redonda do DRAW | `spacing` (fração); filho `MaskGenerator@diameter` (`@radius` na 2.2) = tamanho |
| `gbr_brush` | `.gbr` ou `.gih` (1º quadro) | `filename`, `md5sum`, `spacing`, `scale` |
| `png_brush` | PNG | idem |
| `abr_brush` | amostra de um `.abr` (SPEC-005) | idem + `name` (qual amostra) |
| `svg_brush`, outros | **recusado** com mensagem | — |

**Dinâmicas** (F17, `ui/brush/kpp_dynamics`), lidas dos `<param>` e traduzidas para a variação de carimbo:

| Motor (`paintop`) | Krita | DRAW |
|---|---|---|
| `spraybrush` | `Spray/diameter` × `Spray/scale` = área A | `scatter = A / 2 / tamanho` |
| | `Spray/particleCount` | `dab_count` |
| | `Spray/spacing` (fração da área) | `spacing = Spray/spacing × A / tamanho` |
| | `ShapeDynamics/enabled` + `randomSize` | `size_jitter = 1` (o spray sorteia a escala em 0..1) |
| | `ShapeDynamics/randomRotation` + `randomRotationWeight` | `rotation_jitter = peso × 360°` |
| | `ColorOption/useRandomOpacity` | `opacity_jitter = 1` |
| demais (`paintbrush`...) | `PressureSize` + sensor `fuzzy` em `SizeSensor` | `size_jitter = 1 − mínimo da curva` |
| | `PressureOpacity` + `fuzzy` em `OpacitySensor` | `opacity_jitter = 1 − mínimo da curva` |
| | `PressureRotation` + `fuzzy` em `RotationSensor` | `rotation_jitter = (máx − mín da curva) × 360°` |
| | `PressureScatter` + `ScatterValue` | `scatter = ScatterValue` |

| `sketchbrush` (F18) | — | modo Sketch ligado (a ponta não é carimbada, só define o raio) |
| | `Sketch/lineWidth`, `Sketch/offset` (%), `Sketch/probability` | `sketch_line_width`, `sketch_offset`/100, `sketch_density` |
| | `Sketch/magnetify`, `Sketch/makeConnection` | `sketch_magnetify`, `sketch_link_previous` |
| | `Sketch/distanceOpacity` (arredonda 1 − d²/R² para 0/1) | tamanho ÷ √2 (liga só a menos de R/√2) |
| todos | `PressureSize` + sensor `pressure` em `SizeSensor` | `min_size_ratio` = saída da curva com pressão 0; sem ele, 1 |
| | sensor `pressure` em `OpacitySensor` (a opacidade não tem flag) | `min_density_ratio` = saída com pressão 0; sem ele, 1 |

| todos (F19) | `Texture/Pattern/Enabled` + `Texture/Pattern/Pattern` (`bytearray`: PNG em base64 **duas vezes**) | textura de padrão presa ao canvas |
| | `Scale`, `Brightness`, `Contrast`, `Invert`, `CutoffPolicy/Left/Right` | pré-processamento igual ao `KisTextureMaskInfo` (cinza sobre branco → −brilho → contraste em 0,5 → inverter → corte) |
| | `TexturingMode` 0 / 1 (demais → 0) | multiplicar / subtrair |
| | `Strength` × `Texture/Strength/Value`; `PressureTexture/Strength/` + sensor `pressure` | `texture_strength`; `texture_min_strength_ratio` = saída com pressão 0 |
| | `PaintOpSettings/isAirbrushing`, `PaintOpSettings/rate` | `airbrush`, `airbrush_rate` (carimbos/s pelo tempo do evento) |

O sensor `fuzzy` pode ser o próprio `<params id="fuzzy">` ou um `<ChildSensor id="fuzzy">` de
`sensorslist`; curva ausente = linear 0..1. Cada opção só vale com o `Pressure<X>` dela ligado (no
`Stamp Sparkles` real, `RotationSensor` é fuzzy mas `PressureRotation` está desligado). Da pressão, só o
ponto de pressão zero (a forma da curva não); cor HSV, composição do pincel (ex.: "somar") e,
no sketch, `randomRGB`/`randomOpacity`/`distanceDensity` não são traduzidos.

Ponta: o `resource` cujo `filename` (sem diferenciar maiúsculas) ou `md5sum` bate com o do `Brush`.
Sem recurso embutido (formato 2.2), procura **só pelo nome do arquivo** ao lado do `.kpp` e em
`../brushes/` — o caminho do XML nunca é usado como caminho (o arquivo não escolhe onde se lê).
Não achou → recusa nomeando a ponta.

## 5. Mapeamento para o DRAW

| Origem | Preset do DRAW |
|---|---|
| ponta cinza | PNG cinza (`255 − cobertura`) em `<pasta dos pincéis>/tips/` |
| ponta RGBA (`.gbr` 4 bytes, PNG) | o próprio RGBA em PNG; vira máscara pela mesma regra do "Importar Imagem" |
| nome | `.gbr`: do cabeçalho; `.gih`: linha 1; `.kpp`: `Preset@name`; vazio → `"<arquivo> NNN"` |
| tamanho | maior lado da ponta (× `scale` no `.kpp`); `auto_brush`: `diameter`; limitado a 1..5000 px |
| espaçamento | `.gbr`: %/100; `.kpp`: `spacing`; limitado a 1..200% |

**Fora do escopo** (declarado): o motor de pincel do Krita (curvas de sensor, opacidade/fluxo,
dureza/fade do `auto_brush`, cor HSV, composição do pincel); `svg_brush`/`text_brush`;
`.sut` do Clip Studio. As dinâmicas com equivalente no DRAW estão no §4.

## 6. `.bundle` — pacote de recursos do Krita

Um zip (APPNOTE da PKWARE, little-endian):

| Entrada | Uso |
|---|---|
| `mimetype` | se existir, precisa ser `application/x-krita-resourcebundle`; senão o arquivo é recusado |
| `paintoppresets/*.kpp` | um pincel por preset (§4); a ponta não embutida é buscada **pelo nome** em `brushes/` do próprio zip |
| `brushes/*` (`.gbr`, `.gih`, `.png`) | pontas que **nenhum** preset usou entram sozinhas, como o arquivo importado direto |
| `META-INF/manifest.xml`, `meta.xml`, `preview.png`, demais pastas | ignorados |

Leitor zip (`io/zip_reader`): diretório central; métodos 0 (stored) e 8 (deflate, zlib cru); CRC-32
conferido; criptografia e zip64 recusados; no máximo 10 000 entradas e 64 MiB por entrada; a saída
do deflate nunca passa do tamanho declarado (bomba de descompressão para aí). Arquivo até 512 MiB.

## 7. Achados com arquivo real (`teste.bundle`, 2026-12-07)

- Todos os presets estavam no formato **2.2**, sem recurso embutido: a ponta só existe em `brushes/`.
- 5 de 8 presets usam `auto_brush` (viram a ponta redonda do DRAW com o diâmetro); 3 usam `gbr_brush`
  com `scale` (`Stamp Bokeh`: 126 px × 3,05 → 384 px).
- `fairy-dust.gih` declara 4 quadros e traz 1 (§3).

## 8. Critério de aceite

- `Program/tests/test_gbr_reader.cpp`: v2 cinza (nome UTF-8, espaçamento), v1 (Latin-1, 25%),
  RGBA, `.gih` com 3 quadros; cada prefixo truncado e 12 000 trocas de byte sem crash e sem pixel
  de tamanho errado; recusa de assinatura, versão 3, profundidade 3, espaçamento > 1000, `.gih` com
  0 quadros.
- `Program/tests/test_krita_brush_import.cpp`: `.gbr`/`.gih` viram preset com a ponta recarregada
  idêntica à cobertura; RGBA branco-sobre-transparente vira o alfa; `.kpp` 5.0 com ponta embutida
  (nome, espaçamento, tamanho × escala); `auto_brush` sem PNG; `.kpp` 2.2 recusado sem a ponta e
  aceito com ela ao lado; PNG comum e `.sut` recusados com mensagem; `.bundle` com a mesma
  estrutura do real (presets usam a ponta de `brushes/`, ponta solta entra sozinha, nomes com
  espaço) e zip de outro tipo recusado.
- `Program/tests/test_zip_reader.cpp`: stored/deflate de volta idênticos; CRC errado, criptografia,
  zip64, bomba (declara 100 bytes, produz 5000) e não-zip recusados; todo prefixo e 3000 trocas de
  byte sem crash.
