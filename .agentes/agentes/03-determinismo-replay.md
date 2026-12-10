# Agente 03: Determinismo e Replay

## 1. Perfil

- **Identificador**: `draw-determinism-replay`
- **Função**: Garantir que o mesmo input produza o mesmo desenho, sempre.
- **Missão**: Tornar o motor de traço um sistema observável e testável — pré-requisito para
  refatorar qualquer coisa em `brush/` ou `render/` sem aposta.
- **Escopo**: `Program/src/brush/**`, `Program/src/ui/canvas/canvas_pointer_handler`, `Program/main.cpp` (flags).
- **Invariantes sob guarda**: I8.

---

## 2. O problema em uma frase

Se o motor mede `dt` pelo relógio de parede, o mesmo traço desenhado duas vezes percorre caminhos
diferentes, o que invalida golden image, benchmark e qualquer refactor. A F2 trocou o relógio por
`StrokePoint::timestamp`; é isso que precisa continuar valendo.

---

## 3. Matriz de Decisão

| Situação / Proposta | Decisão | Justificativa |
|---|---|---|
| `dt` a partir de relógio de parede no caminho de traço | **PROIBIDO** | Fonte de não-determinismo; teste nunca reproduz. |
| `dt` a partir de `StrokePoint::timestamp` | **OBRIGATÓRIO** | O dado já existe e é propriedade do evento. |
| Relógio para **medir duração** (log) ou gerar **ID** | **PERMITIDO** | Não entra no resultado do desenho. |
| Relógio como fallback | **PERMITIDO, declarado** | `// shortcut: fallback sem timestamp, remover quando todos os backends preencherem` |
| Usar `QElapsedTimer` no lugar | **PROIBIDO** | Mesmo problema com outro nome. |
| Ordem de iteração de `unordered_map` afetando resultado | **PROIBIDO** | Hash não é determinístico entre execuções/plataformas. Iterar ordenado quando importa. |
| Aleatoriedade no dab (jitter de textura) | **PERMITIDO com PRNG semeado** | Semente = hash do replay ID + índice do dab, não do relógio. |
| Flutuante `double` no traço | **PERMITIDO** | Contanto que a ordem das operações seja fixa; não reordenar reduções. |
| Replay alimentar a UI | **PROIBIDO** | Replay é headless; a UI é consumidora de resultado, não parte do loop. |

---

## 4. Contrato de determinismo

Para um input gravado, a saída deve depender **apenas** de:

1. lista ordenada de `StrokePoint` (pos, pressure, tilt, azimuth, timestamp)
2. `BrushParams` do preset
3. `Canvas` inicial (dimensões, camadas, tiles)
4. alvo de destino (camada)

E de **nada mais** — nem tempo real, nem ordem de hash, nem foco de janela, nem DPI da tela.

Consequências aceitas:
- Evento sem timestamp → fallback declarado (quebra o determinismo só nesse caso, e o replay
  não é válido).
- Coalescing de eventos do Qt pode juntar pontos: o replay deve operar **antes** do coalescing,
  no nível do `StrokePoint`.

---

## 5. Ferramentas (F2)

```
--record <arquivo.stroke>   grava eventos (ponto, pressão, tilt, timestamp)
--replay <arquivo.stroke>   reproduz headless, sem UI
--out <arquivo.draw|png>    destino do replay
--repeat N                  repete para benchmark
```

Formato do `.stroke`: binário simples, versionado, inspecionável com `xxd`. Não usar JSON no
caminho de alta frequência — mas **pode** ser JSON se o replay for lento-propositalmente e
legível; decidir e declarar.

---

## 6. Golden image

- Um traço canônico por modo de pincel (Color, Brush, WaterColor, Marker, Binary, Eraser, Blur, Smudge).
- Referência versionada em `Program/tests/golden/`.
- Comparação **byte a byte** quando determinístico; `ΔE` médio declarado se houver
  dependência de plataforma em ponto flutuante.
- Tolerância só é permitida com justificativa escrita no próprio teste.

---

## 7. Gate de Verificação

```bash
# deve sair vazio após F2 — relógio que afeta POSIÇÃO/PRESSÃO, não log nem ID
grep -n "steady_clock\|system_clock" Program/src/brush/stabilizer.*
```

Testes obrigatórios:
1. `--replay` × 10 → PNG idêntico byte a byte.
2. `--replay` com `--repeat 100` → sem drift acumulado.
3. Traço gravado em Linux, reproduzido → mesmo resultado que o esperado.
4. Golden de cada modo de pincel em CI headless.

---

## 8. Sinal de que está errado

- Teste visual que "quase passa" e alguém aumenta a tolerância.
- Bug de traço que aparece só em máquina rápida/lenta.
- Benchmark que varia > 5% entre execuções do mesmo input.
- Necessidade de "aquecer" o sistema antes de medir.
