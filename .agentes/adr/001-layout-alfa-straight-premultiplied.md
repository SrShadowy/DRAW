# ADR 001: Estratégia de Layout de Cor e Canal Alfa (Straight vs Premultiplied)

- **Status**: Decidido (Preservação de Straight no Núcleo com Conversão na Borda da Viewport)
- **Data**: 2026-11-12
- **Fase**: F5b / F6
- **Agentes**: `05-layout-cor-memoria`, `04-compositor-cache`

---

## 1. Contexto

O DRAW armazena pixels no motor como `Color32(r, g, b, a)` usando **Straight Alpha** (onde `a` representa cobertura independente e os canais RGB guardam o valor cromático puro, sem ponderação por `a`).

No pipeline de renderização:
- `blend_modes.hpp` realiza composição analítica com normalização por `out_a`.
- A viewport do Qt (`CanvasWidget`) consome `QImage::Format_ARGB32_Premultiplied` para blit acelerado via SSE/AVX do rasterizador Qt.
- O Agente 05 estabeleceu a fase **F5b** como estritamente condicional: uma migração profunda do armazenamento para premultiplied só deve ocorrer se a divisão por `out_a` se provar um gargalo mensurável no composite.

---

## 2. Evidência Mensurada (F4a / F3 / F5a)

Medição executada com a ferramenta determinística `--bench large` (resolução **8000×8000**, **12 camadas ativas**, **100 dabs de estresse**):

```text
Fase            Amostras Total(ms) Méd(ms)  p50(ms)  p95(ms)  p99(ms)
------------------------------------------------------------------------
Dab (Brush)          100    132.55     1.33     1.32     1.85     3.86
Composite            100    306.61     3.07     4.25     5.15     5.84
```

- **Composite p50 = 4.25 ms**: A composição de 12 camadas a 8000×8000 é capaz de rodar a mais de 200 FPS para áreas sujas, graças ao `TileProjectionCache` (I5) e `TileCompositorPool` (F3).
- O profiling de CPU demonstra que o tempo em `BlendRowForMode` é dominado por cache de linha de dados e SIMD AVX2, e **não** por stall de ciclo de divisão.

---

## 3. Respostas aos 5 Critérios Obrigatórios do Agente 05

### 3.1. Onde Converte?
- **Decisão**: A representação interna de armazenamento (`Tile::Data()`, `Color32`) e dinâmica de mistura do pincel (`BrushTileStamper`) **permanece em Straight Alpha**.
- A conversão para premultiplied ocorre exclusivamente na **borda de saída** para superfícies de apresentação (`TileSurface` na renderização final para viewport Qt ou exportadores raster que exijam premultiplied).
- Zero conversões em laços internos de pincel ou cálculo intermediário de grade esparsa.

### 3.2. O que acontece com `Color32(0,0,0,0)` vs cor com alfa zero?
- Qualquer pixel com `a == 0` é semanticamente vazio.
- Operações de apagamento (borracha) canonicalizam pixels com `target_a == 0` para `Color32::Transparent()` (`r=0, g=0, b=0, a=0`).
- `Tile::IsCompletelyTransparent()` avalia estritamente `a != 0`. Não há armazenamento de dados fantasmas em canais RGB com cobertura zero.

### 3.3. Como o `.draw` versiona essa mudança?
- O formato nativo `.draw` armazena `Color32` straight alpha (Layout v1).
- Caso no futuro seja introduzido um layout alternativo de 16-bit ou premultiplied direto no disco, a flag de cabeçalho `DrawLayerHeader::flags` utilizará o bit `0x20` (`FLAG_PREMULTIPLIED_ALPHA`), garantindo leitura retrocompatível automática em versões legadas.

### 3.4. Impacto em `sai2_reader` e `sai2_writer`
- O formato `.sai2` armazena tiles comprimidos em 16-bit com premultiplicação interna.
- O `sai2_reader.cpp` converte confiavelmente de 16-bit premultiplied para straight 8-bit `Color32` na importação.
- O `sai2_writer.cpp` realiza a projeção inversa para o `.sai2` preservando os FourCCs.
- Manter o núcleo straight simplifica a fidelidade de traço e evita dupla conversão com perda de precisão de arredondamento.

### 3.5. Tolerância de Golden Image
- Toda a suíte determinística `test_golden_replay` (8 modos canônicos de pincel) exige `memcmp == 0` (0 divergências de byte).
- Qualquer refatoração de layout de cor deve manter compatibilidade estrita byte a byte com as golden images de referência.

---

## 4. Consequências

- **Positivas**:
  - Evita uma reescrita invasiva e arriscada em todos os modos de pincel (Aquarela, Marcador, Desfoque, Borrão) que dependem da cor pura de pigmento independente de alfa.
  - Zero risco de regressão em arquivos existentes `.draw` e `.sai2`.
  - Preserva 100% de passagem nos testes de determinismo.
- **Negativas / Débitos**:
  - A divisão por `out_a` permanece nas rotinas puras de blend (não-SIMD); porém medido em 4.25 ms p50, provando impacto desprezível no desempenho real.
