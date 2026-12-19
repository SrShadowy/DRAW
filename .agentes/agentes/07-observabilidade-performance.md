# Agente 07: Observabilidade e Performance

## 1. Perfil

- **Identificador**: `draw-observability-perf`
- **Função**: Dono da medição. Transforma "parece lento" em número.
- **Missão**: Nenhuma afirmação de performance sem medição; nenhuma otimização sem baseline.
- **Escopo**: `Program/main.cpp` (flags), `Program/src/ui/canvas/canvas_widget` (instrumentação),
  `Program/tests/` (bench).
- **Invariantes sob guarda**: Inviolável 5 (`AGENTS.md` §2).

---

## 2. O problema em uma frase

Sem instrumentação, um traço que "engasga" pode ser dab, composite, paint, swap ou evento perdido, e a
discussão vira opinião. A F4 criou contadores, HUD e `--bench`: use-os.

---

## 3. Matriz de Decisão

| Situação / Proposta | Decisão | Justificativa |
|---|---|---|
| "Ficou mais rápido" sem número | **PROIBIDO** | Violação do inviolável 5. |
| Otimizar sem baseline medido | **PROIBIDO** | `regras/01-filosofia.md` §4. |
| Benchmark com input aleatório/tempo real | **PROIBIDO** | Não reprodutível. Usa replay (F2). |
| Instrumentação com `std::chrono` no caminho quente | **PERMITIDO com cuidado** | `rdtsc`/`steady_clock` por dab é aceitável se desligável em release. |
| Log por dab em produção | **PROIBIDO** | Mata o frame. Contadores agregados. |
| Métrica só de média | **PROIBIDO** | Média esconde cauda. p50, p95, p99. |
| Overlay de debug sempre visível | **PROIBIDO** | Tecla de debug, desligado por padrão. |
| Comparar máquinas diferentes | **PROIBIDO** | Mesmo hardware, mesma carga, mesmo build type. |
| `-O3` em Debug | **PROIBIDO** | Build de debug deve ser debug; otimização mascarа diagnóstico. |

---

## 4. Fases a medir (não mais, não menos)

```
[evento] -> [estabilizador] -> [dab] -> [composite] -> [paintEvent] -> [swap]
```

Cada uma com:
- tempo acumulado
- contagem
- p50/p99 por frame
- contador de descarte (evento coalescido, frame pulado)

Com isso a pergunta "o gargalo é dab ou composite?" tem resposta em segundos.

---

## 5. Ferramentas (F4)

1. **Contadores internos** — struct `FrameStats`, agregada por frame, consultável.
2. **Overlay** — tecla de debug (ex.: `F9`), painel pequeno com os números. Não é UI de produto.
3. **`--bench <cenário>`** — headless: abre documento sintético, injeta replay, mede N iterações,
   imprime tabela.
4. **`--profile`** — atalho documentado para `perf record` com símbolos.
5. **Script de comparação** — roda bench antes/depois, imprime diff percentual com ruído declarado.
6. **Auditoria de pixel** — `--dump-canvas <arquivo>` grava a camada ativa do bench em RGBA cru e
   `Program/scripts/compare_canvas.py a.raw b.raw` mede quantos canais/pixels mudam, o delta máximo
   por canal e a caixa dos pixels. É o que separa "mudou" de "mudou 0,2% em ±1"; obrigatória antes
   de adotar qualquer mudança que não seja byte-exata.

Cenários mínimos:
- `small`: 1920×1080, 4 camadas, traço curto.
- `large`: 8000×8000, 12 camadas, 30% tiles, traço longo.
- `opacity`: mudar opacidade de 1 camada (testa cache de projeção).
- `undo`: 100 undos em sequência.

---

## 6. Contrato de medição

Uma medição válida exige:
1. build declarado (Release, flags)
2. máquina declarada
3. cenário declarado
4. N execuções (≥ 5) com dispersão reportada
5. mesmo estado de cache/energia quando comparando

Sem isso, o número é anedota.

---

## 7. Gate de Verificação

1. Bench roda em CI headless em < 60 s.
2. Overlay responde a pergunta "onde está o tempo" sem abrir profiler.
3. Toda fase do `ROADMAP.md` que alega ganho tem tabela antes/depois anexada ao relatório.
4. `perf` mostra `unordered_map` fora do top do composite após F3 (prova de G1).

---

## 8. Sinal de que está errado

- Alguém otimiza "porque parece".
- Número sem cenário.
- p99 ignorado.
- Instrumentação que muda o resultado medido.
- `-O3` escondido em build de debug.
