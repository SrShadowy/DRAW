# .agentes/AGENTS.md — Porta de entrada (arquitetura de manutenção)

> Complementa as regras gerais em [`regras/`](regras/).
> As regras gerais dizem **como trabalhar**; este arquivo e [`agentes/`](agentes/) dizem
> **o que é inviolável neste código** e **o estado atual** (atualizado em 2026-12-05).
> Escopo: `Program/` (o alvo que o CMake compila). O `src/` da raiz foi removido (Inviolável 8).

---

## 0. Ficha do Projeto

- **Nome / objetivo**: DRAW — estúdio de pintura digital próprio, de traço leve e determinístico.
- **Stack**: C++20 · Qt 6 Widgets · CMake + Ninja · Linux (Wayland/X11) e Windows.
- **Build**: `cmake -B build/Desktop_Debug -G Ninja -S . && ninja -C build/Desktop_Debug`
- **Executar**: `QT_QPA_PLATFORM=offscreen ./build/Desktop_Debug/DRAW` (headless) · `./run.sh`
- **Teste**: CTest em `Program/tests/`, **90/90 passando** (2026-12-11; detalhes no `AGENTS.md` da raiz).
  Comando: `QT_QPA_PLATFORM=offscreen nice -n 19 ctest --test-dir build/Desktop_Debug -j2` (leve: o
  usuário pediu; `-j` alto trava a máquina).
- **Regime**: `A` (projeto próprio, sem upstream de merge). **Ledger**: `n/a`.
- **Fonte de verdade do código**: `Program/src/**` + `Program/main.cpp` (a janela principal fica em
  `Program/src/ui/main_window/startmain.*`; os formulários `.ui`, em `Program/src/ui/forms/`).

Campo vazio ou dúvida → **leia o repositório antes de escrever código**.

---

## 1. Como carregar

| Módulo | Leia quando |
|---|---|
| [`regras/01-filosofia.md`](regras/01-filosofia.md) | começo de qualquer tarefa |
| [`regras/05-sem-regressao.md`](regras/05-sem-regressao.md) | **sempre que for editar** |
| [`ROADMAP.md`](ROADMAP.md) | antes de escolher o que fazer; só a lista |
| [`ROADMAP_DETALHES.md`](ROADMAP_DETALHES.md) | antes de começar um item: contrato, decisões, limites e gate |
| [`done.md`](done.md) | contexto, medições e limitações de fases já concluídas |
| [`agentes/01-invariantes-dominio.md`](agentes/01-invariantes-dominio.md) | `core/`, `Canvas`, `Layer`, histórico |
| [`agentes/02-transacao-undo.md`](agentes/02-transacao-undo.md) | qualquer mutação de documento ou undo |
| [`agentes/03-determinismo-replay.md`](agentes/03-determinismo-replay.md) | `brush/`, ou antes de otimizar render |
| [`agentes/04-compositor-cache.md`](agentes/04-compositor-cache.md) | `render/`, `canvas_widget` paint path |
| [`agentes/05-layout-cor-memoria.md`](agentes/05-layout-cor-memoria.md) | `Color32`, `Tile`, IO, orçamento de RAM |
| [`agentes/06-fronteiras-engine-ui.md`](agentes/06-fronteiras-engine-ui.md) | criar módulo, mover arquivo, Qt no engine |
| [`agentes/07-observabilidade-performance.md`](agentes/07-observabilidade-performance.md) | alegar ganho, medir, benchmark, lentidão |

Relação com a outra pasta: [`agents/`](../agents/) descreve **como o DRAW se comporta** (alvo
funcional). Este `.agentes/` descreve **como este código se mantém** (alvo estrutural). Conflito:
o funcional define *o quê*, o estrutural define *como*, o roadmap define *quando*.

---

## 2. Invioláveis do Projeto (valem sempre, além dos globais)

1. **Identidade é `Layer::Id()`, não índice.** Nem histórico, nem persistência guardam índice
   de camada como identidade.
2. **Toda mutação de documento passa por transação.** Nenhum caminho de escrita em pixel ou
   metadado contorna o histórico.
3. **Engine não conhece Qt.** `core/`, `brush/`, `render/`, `io/` sem `<Q*>` — **G3 = 0 desde F6**
   (`logger` e `brush_tip` foram purificados; adaptadores Qt ficam em `ui/`). Alvo: permanecer 0.
4. **Nenhum hash lookup dentro de loop de pixel.** `GetTile`/`GetPixel` só no nível do tile
   (inclui `FindLayerById`, que é varredura linear).
5. **Sem alegação de performance sem número.** "Mais rápido" exige antes/depois, mesma máquina.
6. **Sem determinismo, não se refatora o motor.** `brush/` usa tempo do evento, nunca relógio.
7. **Layout de arquivo é contrato público.** `.draw`/`.sai2` têm round-trip testado antes de
   qualquer mudança de escrita.
8. **`Program/src` é a única fonte.** O `src/` da raiz foi removido (commit `4989dc2`, 0 arquivos
   versionados); não ressuscitar. Remoção de legado exige pedido explícito (classe 4).
9. **Nada destrutivo sem ordem** — `git reset --hard`, `clean -fdx`, remoção de `mascote/`.
10. **Todo atalho é declarado**: `// shortcut: <limite concreto>, <quando atualizar>`.
11. **Refatorar sempre, condensar nunca.** Guardas curtas (`if (!sel.HasSelection()) return;`) podem ficar
    em uma linha; o proibido é compactar funções médias/maiores, condições longas ou declarações densas
    que prejudiquem a leitura (ver `regras/02-organizacao.md` e `03-modularidade.md`). Fora do estouro
    de teto vale o menor diff de `regras/01-filosofia.md` §2.
12. **Número com semântica tem nome (zero número mágico).** Declare constantes no cabeçalho do próprio
    domínio (`brush_params.hpp`, `tile.hpp`, `canvas.hpp`); `core/base/types.hpp` recebe só primitiva
    compartilhada entre camadas. O passivo de literais não cresce (gate G7; ver `02-organizacao.md`).

---

## 3. Invariantes (o que o código deve garantir)

Afirmações que o sistema deve garantir **sempre**. Detalhe, matriz de decisão e gate de cada uma
estão no agente correspondente; a fase que as restaurou está no `done.md`.
**As 10 foram restauradas entre F0 e F8** (estado verificado em 2026-12-07, CTest 69/69).
As evidências das violações originais são **históricas** — consulte o `git log` e o `done.md`;
não trate as linhas antigas como estado atual.

| # | Invariante | Estado | Fase · Agente |
|---|---|---|---|
| I1 | Identidade de camada estável sob reordenação | OK — `HistoryItem` guarda `LayerId`, `id_to_index_` O(1) | F1 · 01,02 |
| I2 | Toda mutação é desfazível | OK — pixels/metadados/vetores e **seleção** (passo próprio ou anexada ao passo que move/transforma/recorta/redimensiona) | F1, F8 · 02, 11 |
| I3 | Undo tem custo previsível em memória | OK — orçamento em bytes; `Bytes()` conta `capacity()` | F1, F8 · 02, 11 |
| I4 | Tiles vazios voltam ao SO | OK — `PruneEmptyTiles` com chamadores reais + rasterizador Linework | F5a, F8 · 05, 11 |
| I5 | Composição lê tile por ponteiro | OK — `TileRef`/`GetTile` resolvidos antes do laço de pixel | F3 · 04 |
| I6 | Existe um único compositor | OK — só `Renderer::CompositeRect` (G6 = 1) | F3, F8 · 04, 11 |
| I7 | Estado de view não pertence ao documento | OK — `ViewState` separado de `Canvas` | F3 · 04 |
| I8 | Traço reproduzível a partir do evento | OK — `dt` vem de `StrokePoint::timestamp`; golden byte a byte | F2, F8 · 03, 11 |
| I9 | Composição usa um layout de alfa só | OK — ADR-001: straight no armazenamento, premultiplied só na fronteira | F5b · 05 |
| I10 | Round-trip preserva metadados | OK — F0 (`.draw`/`.sai2`) e F8d (apêndice Linework versionado) | F0, F8 · 05, 11 |

Pendências de **escopo funcional** (não são violação de invariante, ver `ROADMAP.md`):
Eraser por segmento, mover/transformar Linework, chunks vetoriais do `.sai2`
e os atalhos fixos do canvas fora do registry da F12.

---

## 4. Gates Verificáveis

Regra que não dá para checar não é regra. Estes comandos são a auditoria:

```bash
# G1 — GetPixel em render/ é sempre por-pixel: alvo zero após F3
grep -n "GetPixel" Program/src/render/*.cpp
# G1b — pontos de resolução de tile. NÃO detecta laço: ler o contexto de cada linha.
grep -rn "GetTile" Program/src/render Program/src/ui/canvas_*.cpp
# G1c — busca de camada no compositor: nunca dentro de laço de pixel.
grep -n "FindLayerById" Program/src/render/*.cpp
# G2 — histórico indexando por posição (deve sair vazio)
grep -rn "GetLayer(item\.index)" Program/src/core/history/history_manager.cpp
# G3 — Qt no engine. Alvo 0, atingido na F6 (nenhum arquivo novo pode entrar aqui).
grep -rln "#include <Q" Program/src/core Program/src/brush Program/src/render Program/src/io
# G3b — direção: core não pode depender de render/brush
grep -rn '#include "\.\./render\|#include "\.\./brush' Program/src/core
# G4 — relógio afetando o RESULTADO do traço (vazio após F2). Log e ID não contam:
# brush_engine.cpp:25,114 (duração, só log) e brush_manager.cpp:167 (ID de preset).
grep -n "steady_clock\|system_clock" Program/src/brush/stabilizer.* Program/src/brush/stroke_point.hpp
# G5 — tamanho de arquivo (limites de regras/03)
find Program/src -name '*.cpp' -o -name '*.hpp' | xargs wc -l | awk '$1>400 && $2!="total"'
# G6 — compositor duplicado (1 após F3)
grep -rn "void Renderer::RenderCanvas\|void Renderer::CompositeRect" Program/src/render/renderer.cpp
# G7 — passivo de literais fracionários por camada. Proibir é inviável; exigir não-crescimento.
for d in core brush render io tools ui; do
  printf '%-8s ' "$d"
  grep -rhoE '[^a-zA-Z_0-9.][0-9]+\.[0-9]+' Program/src/$d --include=*.cpp --include=*.hpp | wc -l
done
```

G1, G1c, G2, G3, G3b, G4 devem ficar **vazios** — todos atingidos. G5 vazio a cada entrega.
G6 deve ter **uma** linha. G7 é **não-crescimento**, não zero: cada número pode cair, nunca subir.
Subiu → a entrega declara a constante ou justifica por escrito no relatório.

**Estado atual (2026-12-07, verificado)**: G1/G1c/G2/G3/G3b/G4 = 0; G5 vazio; G6 = 1;
G7 medido em core 116 · brush 316 · render 34 · io 55 · tools 41 · ui 1092 (F9a/F9b/F9c: io e ui
sem crescimento — arquivos novos nao usam literal fracionario; `settings.bin`/`workspaces.bin`
usam inteiros/CRC; F12 idem).
O gate G7 compara **cada entrega com o HEAD anterior** (não com o baseline abaixo); as altas
acumuladas desde 2026-11-06 foram declaradas entrega a entrega (histórico no `done.md` e no git).
A tabela abaixo é o **baseline histórico**, mantido como referência de não-regressão.

Baseline medido em 2026-11-06 (ponto de partida do roadmap):

| Gate | Estado | Alvo |
|---|---|---|
| G1 `GetPixel` em render | 5 ocorrências (todas em `RenderCanvas`, código morto) | 0 |
| G1b `GetTile` | 2 pontos (`renderer.cpp:127` em laço; `canvas_widget.cpp:388` no nível do tile) | `renderer.cpp:127` fora do laço; `388` permanece |
| G1c `FindLayerById` em render | 2 (`renderer.cpp:44,120`) | 0 dentro de laço |
| G2 histórico por índice | 2 | 0 |
| G3 Qt no engine | 11 arquivos | 1 (`core/base/logger.cpp`) |
| G3b direção de camada | 1 (`core/canvas/canvas.cpp:2` → `render/`) | 0 |
| G4 relógio afetando o traço | 4 linhas (`stabilizer.hpp:47`, `stabilizer.cpp:38,46,64`) | 0 |
| G5 arquivos > 400 linhas | 3 (`sai2_reader` 429, `canvas_widget` 465, `transform_tool` 480) | 0 |
| G6 compositores | 2 | 1 |
| G7 literais fracionários | core 24 · brush 325 · render 81 · io 17 · tools 45 · ui 977 (**1469**) | não crescer |

---

## 5. Relatório Obrigatório

Mesmo formato de [`regras/`](regras/05-sem-regressao.md), sem texto depois:

```text
Changed:      <arquivos tocados>
Class:        <1 interna | 2 aditiva | 3 comportamental | 4 quebra de contrato aprovada>
Hooks:        n/a
Baseline:     <build/testes antes, incluindo falhas pré-existentes>
Verified:     <checks executados: alvo, módulo, sistema, gates G1-G6 afetados>
Not verified: <o que não rodou e por quê>
Limitations:  <risco residual, atalhos, pendência em 1-2 linhas>
```

## 6. Regra Meta

- Tarefa **fora** do `ROADMAP.md` e que não é correção de bug de invariante → escopo novo:
  declare e pergunte. Não abra frente estrutural por conta própria.
- Se o `ROADMAP.md` contradiz o código, o código é a verdade **sobre o estado**, o roadmap é a
  verdade **sobre a intenção**. Atualize o roadmap, não o silêncio.
- Teto deste arquivo: ~150 linhas. Teto de cada agente: ~110. Excedeu, divida por assunto.
