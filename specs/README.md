# Especificações Abertas do DRAW

Descrições de formatos e da matemática do traço, em pseudocódigo, tabelas e fórmulas. Aqui não há
código nem binário de terceiros (ver [`../docs/CLEANROOM_POLICY.md`](../docs/CLEANROOM_POLICY.md)).

## Índice de Especificações

| Arquivo | Assunto | Estado |
|---|---|---|
| [`01_STABILIZER_MATH.md`](01_STABILIZER_MATH.md) | Modelo matemático do estabilizador de linha e interpolação de stylus | ⚠️ **parcialmente implementado** — ver nota abaixo |
| [`02_CANVAS_SPARSE_TILES.md`](02_CANVAS_SPARSE_TILES.md) | Estrutura de memória de ladrilhos esparsos | implementado (`core/sparse_grid`) |
| [`03_SAI2_BINARY_FORMAT.md`](03_SAI2_BINARY_FORMAT.md) | Layout de blocos, FourCC e DPCM do formato `.sai2` | leitura implementada; escrita parcial (ver F0) |
| [`04_SAI1_LEGACY_FORMAT.md`](04_SAI1_LEGACY_FORMAT.md) | Estrutura TIFF do formato `.sai` (versão 1) | leitura implementada |
| [`05_ABR_BRUSH_FORMAT.md`](05_ABR_BRUSH_FORMAT.md) | Pontas amostradas de pincéis do Photoshop (`.abr`) | leitura implementada (`io/abr_reader`); `desc` fora |
| [`06_KRITA_GIMP_BRUSH_FORMATS.md`](06_KRITA_GIMP_BRUSH_FORMATS.md) | Pontas do GIMP/Krita (`.gbr`, `.gih`), presets (`.kpp`) e pacotes (`.bundle`) do Krita | leitura implementada (`io/gbr_reader`, `io/zip_reader`, `ui/brush/kpp_brush_import`, `ui/brush/bundle_brush_import`); validada com `.bundle` real |

## Divergências conhecidas entre spec e código

### SPEC-001 × `brush/stabilizer.cpp`

A spec descreve um **filtro por passo**, com ganho fixo `α(k) = 1/(1 + 0.18·k^1.35)`. O código usa
um **filtro por tempo**, com o `dt` tirado do horário do evento:

```cpp
tau   = 0.012 + 0.0072 * k^1.34          // níveis 1..15
tau   = 0.28 + 0.095 * s                 // S-1..S-7
alpha = clamp(1.0 - exp(-dt / tau), 0.01, 1.0)
```

Os dois suavizam mais quanto maior o `k`, mas **não** geram o mesmo traço, então a spec não serve de
oráculo de teste. A pressão (`β = min(1, 1.5·α)`) confere com a spec. O código ainda garante um passo
mínimo de `min(dist, 0.40)` px, que a spec não tem.

**Pendente**: atualizar a SPEC-001 para o modelo por tempo, que é o implementado.

## Regra de manutenção

- Spec descreve **comportamento**, não código. Não cole código de terceiros, descompilado ou não.
- Spec que contradiz o código: o código é a verdade sobre o **estado**, a spec sobre a **intenção**.
  Atualize a spec ou abra item no `ROADMAP.md` — nunca deixe divergir em silêncio.
- Spec nova só entra com critério de aceite numérico (tolerância, formato, vetores de teste).
- Para o *estado estrutural* do código (invariantes, fases, gates), a fonte é
  [`../.agentes/AGENTS.md`](../.agentes/AGENTS.md) e [`../.agentes/ROADMAP.md`](../.agentes/ROADMAP.md).
