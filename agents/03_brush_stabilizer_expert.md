# 03 — Traço e estabilizador

O traço deve ser suave, previsível e determinístico: a mesma entrada gera os mesmos pixels.

- **Estabilizador** (`brush/stabilizer.*`): desligado, níveis 1 a 15 e S-1 a S-7. É um filtro
  passa-baixa no tempo: quanto maior o nível, mais a ponta demora para alcançar o cursor. Ela
  continua se aproximando mesmo com a caneta parada.
- **Interpolação** (`brush/interpolator.*`): curva de Hermite entre os pontos estabilizados, com os
  carimbos espaçados pela distância percorrida, e não pelo relógio. Pincéis muito grandes (acima de
  200 px) usam um espaçamento mínimo maior.
- **Dinâmica**: pressão e outros sensores controlam tamanho, densidade e afins
  (`brush/brush_sensors.*`).
- **Mistura de tinta**: *mistura com o fundo*, *diluição* e *persistência* (`BrushParams`). O dedo
  está na [ficha 15](15_smudge_finger_spec.md).
- **Presets embutidos**: ficam em `brush/brush_default_presets.cpp` e são recriados a cada execução
  (não são gravados nos arquivos de pincel; a cópia do usuário resolve ponta/textura por caminho,
  inclusive os recursos `builtin:`). O **Lápis Sketch** (`builtin_pencil_sketch`, tópico Lápis) é a versão DRAW
  do "Pencil 1 Sketch (mypaint)" do Krita: ponta pequena e dura, papel procedural no modo Subtrair e
  pressão na opacidade (com degrau) e no espalhamento; o grão vem também da variação de
  tamanho/opacidade por carimbo.

A matemática detalhada está em [`specs/01_STABILIZER_MATH.md`](../specs/01_STABILIZER_MATH.md).
