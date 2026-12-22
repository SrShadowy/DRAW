# GPU no DRAW — estado, dívidas e ordem de progressão

> Guia de manutenção da F64 ("placa de vídeo"). Complementa
> [`.agentes/ROADMAP.md`](../.agentes/ROADMAP.md) (o **quando**) e
> [`.agentes/AGENTS.md`](../.agentes/AGENTS.md) (o **como**/invioláveis). Aqui está o **como manter**:
> inventário, dívidas, alvo arquitetural e passos, com arquivos e números de linha.
> Revisão feita em 2026-12-21 sobre o commit `c4fc367` (F64a + primeira versão da F64d); P0 e P1
> e P2 entregues no mesmo dia, e a camada residente (§3.2), o seletor de placa (§3.3) e a sessão de
> camada comum às ferramentas (§3.5) também. Os números de linha das §1–§3 são do `c4fc367` e andaram com o P0/P1:
> confira pelo nome do símbolo.
> Se o código divergir deste arquivo, o código é a verdade sobre o **estado**; atualize este arquivo.

---

## 0. Regras que não mudam por causa da placa

| Regra | O que exige na prática |
|---|---|
| G3 — engine sem Qt | Interface abstrata vai em `core/`, `brush/` ou `render/`; toda implementação OpenGL fica em `ui/`. Nenhum `<Q*>` no motor. |
| I6 / G6 — um compositor só | A GPU não cria um segundo `Renderer`. Toda composição de documento passa por `Renderer::CompositeRect`. |
| I8 — determinismo | O resultado da placa **não** é byte a bit igual ao do processador. GPU é opt-in e testada por tolerância; `GoldenReplay`/replay continuam válidos só no CPU. |
| I9 / ADR-001 | Straight alpha no documento, premultiplicado só na fronteira. A textura da camada na placa é uma fronteira, precisa de contrato explícito. |
| Sem número, sem "mais rápido" | Toda alegação exige antes/depois, mesma máquina, mesmo cenário, mediana de N (Agente 07). |
| Regras de não-regressão | Cada passo da §5 declara classe 1–4 e roda alvo → módulo → sistema ([`05-sem-regressao.md`](../.agentes/regras/05-sem-regressao.md)). |

---

## 1. Estado atual (2026-12-21)

### 1.1 Inventário

| Subsistema | Código | Papel |
|---|---|---|
| **F64a — vista pela placa** (BETA, desligada de fábrica) | `Program/src/ui/canvas/canvas_gpu_view.{hpp,cpp}`; GL em `canvas_gpu_state.{hpp,cpp}` | Desenha fundo, papel e ladrilhos **já compostos** na imagem do cache da viewport; a imagem volta por `glReadPixels`. Entra só com zoom < 100% ou vista girada, papel opaco e em cores. Teto único de memória de vídeo lido da placa (§3.12). `DRAW_GPU_VIEW=1` força. |
| **F64d — carimbo pela placa** (BETA, desligado de fábrica) | interface sem Qt `Program/src/brush/dab_accelerator.hpp:30-45`; implementação em `Program/src/ui/brush_gpu/` (`gpu_dab_accelerator.{hpp,cpp}`, `gpu_dab_state.*`, `gpu_dab_shaders.hpp`) | Faz a conta por pixel do dedo com patch de mistura na placa. O motor continua dono de onde cai o carimbo, ladrilhos sujos e cópias de desfazer. `DRAW_GPU_STAMP=1` força (`gpu_dab_accelerator.hpp:26`). Só aceita o dedo com patch; filtro em `brush_engine_stamp.cpp:14-24`. |
| **Compositor CPU** (caminho canônico) | `Program/src/render/renderer.cpp:292` (`CompositeRect`) → `renderer_tile.cpp:123-177` → `blend_row.hpp:14-47` | Continua dono do pixel gravado, histórico, sala e exportação. Paralelo por ladrilho com até 12 workers (`renderer.hpp:37-47`). |
| **Comum às duas frentes** (P0 e P1) | `Program/src/ui/gpu/gpu_context.{hpp,cpp}` (`Gpu::Context`), `Program/src/ui/gpu/gpu_status.{hpp,cpp}` (`Gpu::Settings`, `Gpu::Status`) | Um contexto OpenGL por processo; um lugar só para as duas preferências, as duas variáveis de ambiente, quem desenha cada frente, por quê, e os contadores da placa. |
| **Testes** | `cmake/DrawTestSuites.cmake` (`draw_suite_gpu_variant`), fim de `Program/tests/suite_ui.cmake`; `test_gpu_view.cpp`, `test_gpu_dab.cpp`, `test_gpu_status.cpp` | 10 testes de tela rodam uma segunda entrada `<Nome>.Gpu` com `DRAW_GPU_VIEW=1`; provas CPU×GPU são por tolerância; `GpuStatus` confere o motivo de cada volta ao processador. |

Não existe Vulkan, `QGraphicsScene`, `QOpenGLWidget` nem `RenderBackend`. O contexto é um só
(`Gpu::Context`): `QOffscreenSurface` + `QOpenGLContext` 3.3 core profile, sob
`#if QT_CONFIG(opengl)` com ramo `#else` que devolve "não desenhou" no fim de
`canvas_gpu_state.cpp` e de `gpu_dab_accelerator.cpp`.

### 1.2 Números já medidos (RX 9070 XT, 2026-12-21, ROADMAP F64)

| O que | Antes (CPU) | Depois (GPU) | Observação |
|---|---|---|---|
| Vista, folha 3840×2160 girada 15° em 1920×1080 | 4,0–6,1 ms | 0,7–0,8 ms | mediana de 9, **já com leitura de volta** |
| Vista, mesmo caso em 3840×2160 | 24,8–25,0 ms | 3,6–5,2 ms | idem |
| Vista a 100% sem giro | 0,3–3,7 ms | 0,7–6,4 ms | a placa perde por causa do readback; fica no CPU |
| Repintura do traço leve na vista GPU | ~0,07 ms | ~0,45–0,5 ms/evento | piora aceita para manter o mesmo filtro |
| Repintura com pincel gigante | — | ~7 ms | reenvia os 135 ladrilhos sujos |
| Óleo Real, 600 px | 8,9 ms | 0,7 ms | tempo do motor por evento, com volta aos ladrilhos |
| Óleo Real, 1500 px | 69,8 ms | 3,3 ms | diferença máxima de 1 nível |
| Óleo Real, 5000 px | 709,5 ms | 52,2 ms | idem |
| `GpuDab` (6 pincéis, 24 eventos) | — | — | média 0,002–0,007 nível/canal, máxima 1–2 |
| Dedo de mistura na sonda, 5000 px | 16,4 ms/carimbo | 0,32 ms/carimbo | sem dither do motor; erro acumula |
| Pigmento, 2000–5000 px | 95–187 ms/evento | **não medido** | o caso mais caro do CPU segue sem medição na placa |

Fonte integral: `.agentes/ROADMAP.md:766-777`, `:788-805`, `:830-842`, `:869-917`.

### 1.3 Como o pixel chega à tela

```
paintEvent (canvas_widget.cpp:275)
  → CanvasRenderHandler::Paint (canvas_render_handler.cpp:243-301)
      → dentro do traço: PaintContent só na região suja (260-272)
      → fora do traço: EnsureViewportCache → drawImage do cache (274-287)
  → CanvasGpuView::BuildViewportImage / PaintContent (canvas_gpu_view.cpp:111-124)
      → GPU: GpuState::Render (canvas_gpu_state.cpp:260-343) → glReadPixels → QImage
      → CPU: CanvasOverlayRenderer::PaintCanvasContent (canvas_overlay_renderer.cpp:141-205)
  → DrawOverlays: contorno, seleção, cursores, HUD (canvas_render_handler.cpp:334-397)
```

Composição de um ladrilho (CPU): `renderer_qt_adapter.hpp:50-79` → `CompositeTilesInto`
(`renderer.cpp:237-290`) → `CompositeSingleTile` → `BlendLayerRow` → `WriteTileSurfaceRegion`
(`tile_pixel_convert.hpp:33-41`). O resultado é um `QImage` ARGB32 premultiplicado por ladrilho.

### 1.4 Como um carimbo chega ao ladrilho

```
StrokePoint → BrushEngine::PrepareDab (brush_engine.cpp:236-347)
  → CollectDabTileWorkItems (brush_ink_dynamics.cpp:234-327)  [copia 256 KB/tile p/ desfazer]
  → StampOne (brush_engine_stamp.cpp:94-118)
      → StampPaint (55-68): BrushTileStamper::StampBatch (CPU)  OU  DabAccelerator::Stamp (GPU)
      → FlushAcceleratedPixels(): glReadPixels + memcpy por linha (gpu_dab_accelerator.cpp:187-209)
  → NoteDirty → composição → tela
```

A unidade de dados já é amigável à placa: `Tile::SIZE = 256`, `BYTE_SIZE = 262144`, `Data()`
contíguo, `Revision()`/`MarkDirty()` (`core/tiles/tile.hpp:10-19, 39-64`).

---

## 2. Dívidas de manutenção (o que torna difícil dizer "o que é GPU")

| # | Sintoma | Onde | Consequência |
|---|---|---|---|
| **D1** ✅ P0 | Dois contextos GL e duas implementações da mesma canalização | `canvas_gpu_state.cpp:62-99` (`GpuState`) e `gpu_dab_gl.cpp:16-44` (`GlHost`/`Uniforms`): surface, contexto, funções, constantes 3.3 (`:22-23` / `:12-13`), compilar shader (`:153` / `:16-30`), textura (`:233` / `:87-99`), FBO (`:204` / `:101-116`), quad (`:76-77` / `:118-121`) | Correção de contexto, extensão, *context lost* ou Windows/Wine precisa ser aplicada duas vezes. |
| **D2** ✅ P0 | Dois singletons com vidas diferentes | `GpuState` é filho de `QCoreApplication` (`canvas_gpu_state.cpp:60-62`); `GpuDabAccelerator::Shared()` usa `qAddPostRoutine` (`gpu_dab_accelerator.cpp:31-45`) | Ordem de destruição e fallback não têm um dono só. |
| **D3** | Nenhum backend comum | `Renderer` é concreto (`render/renderer.hpp:56`); `TileSurface` é struct (`render/tile_pixel_convert.hpp:10-16`); `CanvasGpuView` é classe estática; única interface é `DabAccelerator` | "O que roda na GPU" é decidido em quatro lugares: `WantsGpu` (`canvas_gpu_view.cpp:88-95`), `StrokeFitsAccelerator` (`brush_engine_stamp.cpp:14-24`), preferências (`startmain_settings.cpp:141-142`) e env vars. |
| **D4** ✅ P2 | Gate de capacidade escrito à mão | `StrokeFitsAccelerator` enumera cerdas, fita, borda, umidade, seleção, máscara, ponta animada... (`brush_engine_stamp.cpp:14-24`) | Recurso novo pode entrar na GPU e gerar pixel errado, ou ficar de fora para sempre. Padrão seguro deveria ser CPU e o backend é que declara o que aceita. |
| **D5** ◐ | A mesma matemática em C++ e GLSL | `kMixSpaceGlsl` (`gpu_dab_shaders.hpp`) usa `pow/log/exp` exatos contra tabelas em `brush/color_mix.cpp`; `DitherUnit`/`Quantize` repetem a **fórmula** do motor; textura RGBA8 premultiplicada (`gpu_dab_state.cpp`) contra straight no documento | As constantes (curva sRGB, dither, quantização, faixas) agora saem de `brush/color_math.hpp` e `MixSpace()` e são geradas no GLSL — mudar número é um lugar só. A forma das fórmulas continua em C++ e GLSL; mudar a fórmula ainda exige espelhar e o `GpuDab` pega a divergência por tolerância. |
| **D6** ✅ P1 | Configuração e diagnóstico duplicados | `DisplaySettings` com `gpu_view` + `gpu_stamp` (`io/user_settings_display_io.hpp:16-22`), duas checkboxes (`preferences_dialog.cpp:62-63, 315-316`), duas env vars; `CanvasPerfMonitor` mede Dab/Composite/Paint mas não o backend (`canvas_perf_monitor.hpp:36-39`) | Fallback é silencioso; não dá para saber, no log ou no HUD, se a placa realmente entrou nem por que saiu. |
| **D7** | Revisão do ladrilho não é usada na sincronização | `UploadTiles` guarda um `set<TileKey>` "já enviado no traço" (`gpu_dab_state.cpp:88-107`); `Tile::Revision()` existe (`core/tiles/tile.hpp:63`) mas não é consultada | Se a CPU escrever no ladrilho durante o traço (simetria/coop), a textura fica velha — é o que o ROADMAP:865-867 aponta. |
| **D8** | Benchmarks com protocolos diferentes | `view_bench_probe`, `stamp_gpu_probe`, `oil_gpu_bench_probe` (`Program/tests/own_executables.cmake:120-139`): mediana de 9 vs 7, uma rodada, folhas diferentes | Números não são comparáveis entre si e nada foi medido na janela de verdade (ROADMAP:858-859). |

Documentação também divergiu: `ctest -N` nesta máquina dá **69** entradas; `AGENTS.md:21` diz
69/69, `.agentes/AGENTS.md:16` diz 90/90, `.agentes/ROADMAP.md:783` diz 68/68 e
`docs/MODULES_AND_TESTING.md:3,22` diz 87. `.agentes/done.md` não cobre F64 e não existe ADR de GPU.

---

## 3. O que falta acelerar (por ordem de ganho esperado)

| # | Alvo | Por quê | Dependência |
|---|---|---|---|
| **A1** | **Tirar a leitura de volta** (F64b, ROADMAP:812-814) | Maior ganho e pré-requisito de todos os outros. Protótipo: 3,6 → 0,4 ms sem readback. Hoje a vista a 100% fica no CPU, a repintura do traço piora (0,07 → 0,5 ms) e o pincel gigante reenvia ~7 ms de ladrilhos. O canvas vira superfície da GPU e as sobreposições vão por cima. | Nenhuma; muda a base do `CanvasWidget` |
| **A2** | **Compor os ladrilhos na placa** (F64c, ROADMAP:815-817) | A composição do carimbo gigante custa ~10–12,6 ms por carimbo. `BlendLayerRow`/`BlendRowForMode` (`render/blend_row.hpp:14-47`) já operam ponteiros contíguos. Modos de conta inteira são exatos; os demais precisam de tolerância. | A1 (senão o readback come o ganho). Respeitar I6/G6. |
| **A3** | **Estender o carimbo** (ROADMAP:863-867) | Modo Cor e dedo regular já medidos na sonda (5000 px: 8,9–9,4 ms no motor contra 0,24–0,27 ms na placa **sem** readback); depois Pincel/aquarela. Antes, resolver straight vs premultiplicado e 8-bit com dither vs 16-bit para o erro não acumular. | A1; A2 ajuda |
| **A4** | **Liquify na placa** | `WarpRows` (`core/liquify/liquify_warp.cpp:165-191`) é reamostragem bilinear com campo linear contíguo (`LiquifyNodeBlock`, `core/liquify/liquify_field.hpp:33-48`), sem dependência entre pixels. Mesmo o caso identidade gasta `memcpy` por linha (`liquify_warp.cpp:153-163`). Cabe a arquitetura textura-da-folha + caixa suja do `GpuDabAccelerator`. | A1; reusa `GpuContext` |
| **A5** | **Simetria, sala e traço em segundo plano** | Hoje recusados pelo filtro e pela checagem de thread (`gpu_dab_accelerator.cpp:54`, `brush_engine_stamp.cpp:14-24`). Pedem sincronização por revisão de ladrilho e contexto por thread (ou fila na thread da UI). | D7 resolvido |
| **A6** | **Levantar restrições da vista** | Com a camada residente, papel transparente, preto-e-branco, as restrições de tamanho/memória e a borda serrilhada da vista girada deixam de ser necessários. | A1 |
| **A7** | **Conferência (fora do código)** | Olho nu, Windows/Wine e placa integrada: nada foi feito (ROADMAP:809-811, :863). Dois contextos offscreen duplicam o risco. | A1–A3 |

**Ressalva que reorganiza a prioridade:** o gargalo do acelerador atual não é o shader — é
`glReadPixels` + upload por passo somado às cópias de 256 KB por ladrilho para o desfazer. No
pincel gigante, o limite já é banda de memória: o CPU usa até 24 threads e 12 workers no
compositor. **Só compensa manter a camada na placa por mais tempo** — A1 é pré-requisito, não
apenas uma melhoria.

### 3.1 Medido na tela de verdade (2026-12-21) — onde o tempo está agora

`stroke_window_probe 9999 12` (Óleo Real pelo `CanvasWidget`, folha 9999×9999 cheia, 1 camada,
janela 1920×1080, plataforma `offscreen`, mediana de 12 eventos andando 10% do diâmetro; "evento" é
do envio do movimento até a tela acabar de repintar):

| Pincel, zoom 10% | Tudo no CPU: evento | Carimbo pela placa: evento | motor | compor | pintar |
|---|---|---|---|---|---|
| 600 px | 10,1 ms | 1,0 ms | 0,7 | 0,1 | 0,1 |
| 1500 px | 72,3 ms | 4,2 ms | 3,3 | 0,4 | 0,5 |
| 5000 px | 756,3 ms | 64,7 ms | 54,2 | 5,1 | 5,6 |

A 100% de zoom os números são os mesmos ou menores (5000 px: 55,6 ms; motor 53,4, compor 0,7,
pintar 1,4). **Compor e pintar a tela somam 16% do evento no pior caso e menos de 1 ms nos
outros**: levar só a composição (A2) ou só a vista (A1 sem a camada residente) para a placa não
muda o que a mão sente.

Dentro do passo acelerado do motor (medição temporária com `glFinish` por etapa, folha 9999²,
12 eventos, já retirada do código):

| Pincel | enviar ladrilhos | absorver o patch | depositar | ler de volta | copiar para os ladrilhos |
|---|---|---|---|---|---|
| 600 px (58 carimbos) | 2,8 ms | 7,3 | 5,8 | 4,1 | 1,2 |
| 1500 px (52 carimbos) | 6,1 ms | 8,4 | 9,3 | 39,0 | 11,3 |
| 5000 px (52 carimbos) | 28,0 ms | 55,5 | 58,9 | **329,3** | **123,1** |

No pincel de 5000 px, ler de volta (27 ms por evento, ~100 MB) e copiar (10 ms) são **72% do passo**;
os três programas da placa somam 23%. É banda de transferência da placa para a memória: não melhora
com shader, só deixando de trazer os pixels a cada evento.

Feito com esse dado: a cópia de volta aos ladrilhos em paralelo a partir de 128 ladrilhos por volta
(`kParallelCopyMinTiles`). `oil_gpu_bench_probe 9999 12`, três rodadas: 5000 px **52,2–53,8 →
46,1–48,3 ms** por evento; 1500 px 3,3–4,3 → 3,4–3,7 (sem mudança). Recusado no caminho: o mesmo
com limiar de 16 ladrilhos piorou o de 1500 px (4,3 → 6,5 ms), porque abrir as threads custa mais
que copiar ~40 ladrilhos.

**O que isso muda na ordem:**

- P3 e P4 **separados** rendem pouco. O que resta de grande (a leitura de volta do pincel gigante)
  só some com os dois juntos **e** a camada residente: tela e composição lendo a camada direto da
  placa, e os ladrilhos recebendo os pixels só no fim do traço.
- Esse ganho é do pincel gigante (acima de ~3000 px). Até 1500 px o evento já custa 1 a 4 ms.
- P5 (mais pincéis na placa) não depende de P3: o carimbo ganha mesmo com a leitura de volta
  (13× a 21× no Óleo Real). É o passo de menor risco com ganho medido.

### 3.2 Camada residente — entregue em 2026-12-21 (no lugar de P3 + P4 como estavam escritos)

A §3.1 mostrou que o que pesa é trazer a caixa do carimbo de volta a cada evento. A saída não
precisou trocar a base da tela (`QOpenGLWidget`) nem compor a pilha inteira na placa:

- **A camada riscada mora na placa durante o traço.** `DabAccelerator::StepEnded()` é o fim de um
  evento; o acelerador residente não faz nada nele. `Flush()` ("ladrilhos em dia agora") fica para o
  fim do traço (`BrushEngine::EndStroke`, antes de podar) e para quem precisar dos ladrilhos antes.
- **A tela mostra só a região riscada a partir da placa.** Para cada ladrilho em que a placa está à
  frente da memória, `GpuStrokeView` desenha `papel ⊕ camadas de baixo ⊕ camada riscada ⊕ camadas
  de cima` e lê de volta **só os pixels da janela** (1 a 8 MB em 1920×1080, contra ~100 MB da caixa
  do pincel de 5000 px). O `CanvasWidget` continua um widget comum: o resultado é pintado por cima
  do conteúdo de sempre (`CanvasStrokeHandler::PaintResidentStroke`).
- **O que está embaixo e em cima não muda no traço**: é composto pelo compositor de sempre
  (`Renderer::ComposeTileStraight`, I6) uma vez por ladrilho e enviado como textura. Não existe um
  segundo compositor: G6 continua com uma linha.
- **Os ladrilhos sujos esperam.** `CanvasRenderHandler::FlushPendingDirtyTiles` não recompõe
  enquanto o traço está residente; ao soltar, os pixels voltam de uma vez e tudo é recomposto.

Quando vale (`render/layer_sandwich.{hpp,cpp}`, `ResolveLayerSandwich`): a camada riscada usa
mesclagem Normal, sem máscara, sem recorte, sem cor de camada e sem contorno (nem dela nem de pasta
em volta); nada acima dela usa modo de mesclagem nem está recortado por ela. Modo de mesclagem
**abaixo** não atrapalha. Papel transparente e vista em preto e branco também tiram o traço do modo
residente (`GpuStrokeView::WhyNot`). Fora disso o traço é o da F64d de antes: acelerado, com os
ladrilhos voltando a cada evento.

Medido com `stroke_window_probe 9999 12` (mesma cena da §3.1, plataforma `offscreen`, mediana por
evento; "antes" é o carimbo pela placa devolvendo os pixels a cada evento):

| Pincel | zoom | Tudo no CPU | Antes | Camada residente | Soltar a caneta (CPU → residente) |
|---|---|---|---|---|---|
| 600 px | 10% | 9,9 ms | 1,0 ms | 0,7 ms | 20,1 → 19,6 ms |
| 1500 px | 10% | 71,0 ms | 4,2 ms | 2,1 ms | 36,4 → 26,6 ms |
| 1500 px | 100% | 76,1 ms | 6,1 ms | 4,2 ms | 16,3 → 9,3 ms |
| 5000 px | 10% | 754,0 ms | 64,7 ms | **14,3 ms** | 201,6 → 137,6 ms |
| 5000 px | 100% | 705,5 ms | 55,6 ms | **13,9 ms** | 87,3 → 82,3 ms |

Uma rodada de 12 eventos por linha. O tempo de soltar inclui trazer de volta o traço inteiro.

Provas:

- `LayerSandwich` (motor): as três partes juntas dão a imagem do compositor com no máximo 2 níveis
  de diferença (o compositor arredonda a cada camada); cada caso que não se separa tem o seu motivo.
- `GpuDab`: o traço residente grava o documento **idêntico, byte a byte**, ao do traço que devolve
  os pixels a cada passo (mesmos programas; muda só a hora de devolver).
- `GpuResidentUi` (janela de verdade, 5 camadas, uma de multiplicar abaixo): a tela a cada evento
  contra o caminho todo pelo processador. 100%: média 0,66 e máxima 2 níveis; 50%: 0,38 e 3;
  200%: 1,00 e 15, com 0,11% dos pixels acima de 6; 100% girada 20°: 0,72 e 35, com 0,03% acima
  de 6. Depois de soltar: máxima 1. Com uma camada de multiplicar acima, o traço sai do modo
  residente e a tela segue certa (máxima 1).

Limites declarados:

- Com escala ou giro, a tela **durante o traço** difere mais nas bordas duras de transparência: a
  placa filtra cada parte e depois compõe; o processador compõe e depois filtra. Some ao soltar.
  O conserto é compor em resolução nativa numa textura e filtrar depois (não feito).
- A região riscada é pintada pela placa por cima de uma tela pintada pelo processador. Em 100% as
  duas caem no mesmo pixel; com escala há a diferença de filtro acima entre o que foi riscado e o
  que não foi, até soltar. Não foi conferido a olho.
- Tudo que lê os ladrilhos da camada riscada **durante** o traço vê o estado de antes do traço. O
  autosave já espera o traço acabar (`StrokeBusy`); o navegador mostra a miniatura atrasada até
  soltar. A pergunta "os ladrilhos estão atrasados?" é uma só, `BrushEngine::TilesDeferred()` (o
  acelerador só declara `DefersTileWriteback()`); quem passar a ler ladrilhos no meio do traço
  chama `BrushEngine::FlushAcceleratedPixels()` antes.
- A volta dos pixels no fim é de uma vez: a caixa do traço inteiro na memória (até 4 bytes por
  pixel da folha, ~400 MB numa folha 9999² toda riscada) e a pausa da tabela ao soltar.
- Máscara, recorte, cor de camada, contorno e modo de mesclagem na camada riscada ou acima dela
  deixam o traço fora do modo residente, sem aviso além do HUD ("ativo" em vez de "ativo, camada
  na placa").
- Medido só em `offscreen` e com uma camada; com camadas abaixo ou acima, o primeiro evento sobre
  cada ladrilho paga a composição dessas partes (não medido).

### 3.3 Escolher a placa — entregue em 2026-12-21

Pedido do usuário: quem tem notebook com placa integrada e dedicada precisa poder mandar o trabalho
para a dedicada, porque a escolha automática do sistema cai quase sempre na integrada (a que
acende a tela). Como o contexto do DRAW não tem janela (o resultado volta por leitura), a placa do
trabalho não precisa ser a da tela.

- **Preferências → Placa de vídeo** (`ui/preferences/gpu_preferences_page.{hpp,cpp}`): tudo de GPU
  numa aba só. Três blocos: a placa usada (seletor), o que a placa faz (as duas opções BETA, que
  saíram da aba Geral) e o estado de agora (`Gpu::Status`, atualizado enquanto a aba aparece).
- **Lista e escolha** em `ui/gpu/gpu_devices.{hpp,cpp}`: `Gpu::ListDevices()` e
  `Gpu::ApplyDevicePreference(id)`. `Gpu::Context` passou a guardar o nome que o driver dá à placa
  em uso (`RendererName`) e a dizer se o sistema já decidiu a placa da sessão (`WasCreated`).
- **Gravação**: apêndice próprio `DRAWGPU1` no fim do `settings.bin`
  (`io/user_settings_gpu_io.{hpp,cpp}`), com o identificador da placa; vazio = automática. Arquivo
  antigo lê "automática".

Como cada sistema escolhe:

| Sistema | Lista | Como a escolha vale |
|---|---|---|
| Linux | uma entrada por placa PCI em `/sys/class/drm/cardN`, com o nome da base `pci.ids` do sistema e a marca de qual é a da tela (`boot_vga`) | `DRI_PRIME=pci-<endereço>` antes de o contexto existir (Mesa); com o driver proprietário da NVIDIA, também `__NV_PRIME_RENDER_OFFLOAD` e `__GLX_VENDOR_LIBRARY_NAME` |
| Windows | os nomes dos adaptadores (`EnumDisplayDevices`), em duas entradas: alto desempenho e economia de energia | o perfil por aplicativo em `HKCU\Software\Microsoft\DirectX\UserGpuPreferences`, a mesma chave de Configurações → Tela → Elementos gráficos; o Windows não deixa apontar uma placa pelo nome |
| outros | vazia | só a automática |

**A troca vale ao reiniciar o DRAW.** O sistema decide a placa quando o contexto de OpenGL é criado
(na primeira vez que a vista ou o carimbo usam a placa); a escolha gravada é aplicada na abertura
do programa, antes disso. A aba avisa quando a escolha do seletor ainda não é a da sessão.
"Automática" não mexe em nada: um `DRI_PRIME` posto à mão, ou uma escolha feita nas Configurações
do Windows, continua valendo.

Verificado nesta máquina (duas placas AMD): a lista mostrou `AMD Radeon 610M` e
`AMD Radeon RX 9070/9070 XT/9070 GRE` (a da tela); pedindo cada uma, o contexto foi criado em
"AMD Ryzen 9 7900 … raphael_mendocino" (a integrada) e em "AMD Radeon RX 9070 XT". Teste
`GpuDevices`: a listagem contra uma pasta de mentira no formato do `/sys` (integrada Intel,
dedicada NVIDIA e um modelo que a base não conhece) e a página contra as preferências que ela
edita, incluindo a escolha gravada de uma placa que saiu da máquina.

Limites declarados:

- **Windows: escrito e compilado para Windows, nunca executado.** Nem a lista, nem a gravação na
  chave do registro, nem o efeito na placa usada foram vistos rodando.
- **NVIDIA com driver proprietário no Linux: não testado** (não há uma nesta máquina).
- Não há troca de placa com o programa aberto: seria preciso recriar o contexto e tudo que mora
  nele (programas, texturas, a camada residente).
- O nome vem da base `pci.ids`; sem ela a lista mostra fabricante e números ("AMD (1002:7550)").
- A lista não diz qual placa é mais rápida nem escolhe pela pessoa.

### 3.4 Quanto cada pincel custa hoje no processador (2026-12-21) — a ordem do P5

`brush_cost_probe 6000 8`: cada pincel de fábrica riscando numa folha 6000×6000 cheia, tempo do
motor por evento da caneta (mediana de 8 eventos andando 10% do diâmetro; uma rodada), e o que o
traço usa que a placa ainda não declarou (`StrokeRequirements` contra
`GpuDabAccelerator::Capabilities`):

| Pincel | 600 px | 1500 px | 5000 px | Falta para a placa |
|---|---|---|---|---|
| Desfoque | 9,7 ms | 59,1 ms | **623,1 ms** | desfoque |
| Borrão de Óleo | 9,1 | 70,8 | **608,1** | mistura dentro da ponta |
| Óleo Real | 8,2 | 72,6 | 594,5 | nada (já vai pela placa) |
| Borrão / Smudge | 5,1 | 24,0 | **170,7** | dedo sem mistura |
| Renda (Fita) | 2,4 | 14,1 | 138,6 | modo Cor, fita |
| Pincel de Tinta | 1,6 | 10,3 | 95,4 | modo Cor, pincel que carrega tinta |
| Cerdas | 1,2 | 5,6 | 44,8 | modo Cor, pincel que carrega tinta, cerdas |
| Aquarela Suave | 0,8 | 3,1 | 18,1 | modo Aquarela |
| Aerógrafo | 0,8 | 2,6 | 17,5 | modo Cor |
| Marcador | 0,9 | 2,7 | 17,3 | modo Marcador |
| Pincel Óleo | 0,9 | 2,9 | 15,9 | modo Pincel |
| Lápis Sketch | 0,8 | 1,6 | 12,0 | modo Cor |
| Pincel Chato | 0,7 | 2,2 | 10,9 | modo Cor |
| Caneta Tinta | 0,6 | 2,1 | 8,9 | modo Cor |
| Borracha | 0,2 | 1,0 | 6,1 | borracha |
| Corrente | — | — | — | modo Cor, ponta animada (o espaçamento dela é maior que o passo da sonda: não carimbou) |

O que a tabela diz:

- **Os pincéis de mistura e arraste são os caros**; os modos simples (Cor, Pincel, Aquarela,
  Marcador, Borracha) custam de 0,2 a 3 ms até 1500 px e de 6 a 18 ms em 5000 px. Levar os simples
  para a placa só muda alguma coisa no pincel gigante.
- **Borrão de Óleo** pesa o mesmo que o Óleo Real e só falta **uma** peça (a mistura dentro da
  ponta): é o próximo com melhor retorno.
- **Desfoque** é o mais caro de todos e não reaproveita nada do que existe (lê os vizinhos, com
  ordem entre carimbos).
- **Borrão / Smudge** (dedo sem mistura) já rodou no protótipo: 16,4 → 0,32 ms por carimbo.
- **Pincel de Tinta** usa o mesmo patch de mistura do Óleo Real, em modo Cor.
- **Fita e Cerdas** pesam, mas são os difíceis: não são um carimbo por passo.

Ordem do P5 por esse número: Borrão de Óleo → Borrão / Smudge → Pincel de Tinta → Desfoque →
(Fita, Cerdas) → modos simples. Seleção ativa e transparência travada entram junto do primeiro,
porque derrubam qualquer um deles para o processador.

### 3.5 Uma camada de comunicação para todas as ferramentas — `Gpu::LayerSession` (2026-12-21)

Pedido do usuário: com a GPU ligada, as ferramentas devem ir pela placa sem que cada uma precise
refazer a ligação com ela. A parte que **não depende da ferramenta** saiu do acelerador do pincel
e virou `Gpu::LayerSession` (`ui/gpu/gpu_layer_session.{hpp,cpp}`):

| O que toda operação pela placa precisa | Onde mora |
|---|---|
| A camada como textura da folha, enviada ladrilho a ladrilho conforme o trabalho chega | `UploadTiles(box)` |
| Onde desenhar: a camada como alvo, e uma cópia do trecho "como estava antes" | `BindLayerTarget()`, `CopyBox(box)` |
| Registrar onde a placa ficou à frente da memória | `MarkAhead(TileRegion)` |
| Devolver os pixels aos ladrilhos, de uma vez, em paralelo | `Flush()` |
| Mostrar na tela direto da placa enquanto os ladrilhos esperam (camada residente) | `BeginResident()`, `PaintResidentOver()` |
| Limites da placa e motivo de recusa (lado de textura, teto de memória, thread) | `Begin()` devolve o motivo |

O carimbo (`GpuDabAccelerator`) ficou só com o que é dele: os dois programas, o patch de tinta e as
máscaras da ponta e da textura. `GpuStrokeView` (a vista da camada residente) foi para `ui/gpu/`
junto da sessão e fala em `Gpu::TileRegion`, não mais no `TileWorkItem` do carimbo.

**Como uma ferramenta nova entra na placa** (liquify, desfoque, transformar, mover):

1. Um objeto pequeno com `Gpu::LayerSession` dentro: `Begin(canvas, grade, memória_extra, maior_lado)`.
2. Para cada passo: `UploadTiles` do que vai ler e escrever, `CopyBox` se lê e escreve no mesmo
   lugar, `BindLayerTarget`, o programa dela, `MarkAhead` do que pintou.
3. `Flush()` quando os ladrilhos têm de valer, ou `BeginResident` para a tela acompanhar sem
   esperar; `End()` ao terminar.
4. Do lado do motor, a interface da ferramenta (como `DabAccelerator` para o pincel) e, no teste,
   a comparação por tolerância contra o processador.

**O que a camada resolve e o que ela não resolve.** Ela tira de cada ferramenta toda a
canalização (cerca de dois terços do que o acelerador do pincel tinha). Ela **não** faz a conta da
ferramenta rodar na placa sozinha: a conta por pixel de cada uma (o que um carimbo, um desfoque ou
um liquify faz com cada pixel) ainda precisa existir como programa da placa. Hoje essa conta existe
duas vezes para o que já foi levado, uma no motor e uma em GLSL, amarradas pelas constantes
compartilhadas (`brush/color_math.hpp`) e pelo teste por tolerância. Para existir uma vez só há
dois caminhos, e os dois são decisão de projeto:

- **Fonte única com o processador como está:** escrever cada conta num subconjunto que é C++ e
  GLSL ao mesmo tempo e incluir o mesmo texto dos dois lados. O motor de hoje usa `double`, tabelas
  e SSE2 e tem goldens fixados por hash; trocar a conta dele pela compartilhada muda os pixels do
  processador (classe 4, com a auditoria de goldens da F13/E4).
- **A placa como motor principal:** a conta existe só em GLSL e o processador vira a alternativa
  (lenta, ou por OpenGL em software). É o desenho dos programas feitos para GPU desde o começo;
  aqui quebra o replay determinístico e os invariantes I8.

Enquanto essa decisão não for tomada, vale o que existe: cada ferramenta levada tem as duas contas
e um teste que as compara.

Verificado: `GpuDab`, `GpuResidentUi`, `GpuStatus` e `GpuDevices` com **os mesmos números de antes
da extração** (a troca é só de organização).

### 3.6 Borrão de Óleo, seleção e transparência travada pela placa (2026-12-21)

Decisão do usuário: **duas contas, testadas** (o processador segue como referência exata; cada
ferramenta levada ganha a conta em GLSL e um teste por tolerância). Primeira leva depois da sessão:

- **Mistura dentro da ponta** (`DabFeature::TipMix`, o que faltava ao Borrão de Óleo). A tinta sob
  o círculo do carimbo é somada na placa por redução em níveis (blocos de 8×8 até 1×1,
  `gpu_dab_tip_mix.cpp`), sem trazer nada de volta. O patch guarda a tinta de antes do puxão; quem
  o lê (o depósito e a absorção seguinte) aplica o puxão na leitura (`PullToTipMean`), o que poupa
  uma passada inteira pelo patch por carimbo. O motor pede pela mesma chamada da absorção
  (`MixPatchAbsorb::tip_radius`, `tip_mix`).
- **Transparência travada** (`DabFeature::LockedAlpha`): a mesma regra de `ApplyMixPixel`.
- **Seleção** (`DabFeature::Selection`): `Gpu::SelectionMask` (`ui/gpu/`), para qualquer
  ferramenta. Retangular vai só pela caixa; por máscara, uma textura de um canal do tamanho da
  folha, enviada ladrilho a ladrilho e guardada enquanto a seleção for a mesma.

Diferença para o processador (`GpuDab`, folha 2048²): Borrão de Óleo 120 / 420 / 2400 px, média
0,001–0,002, máxima 2 níveis; trava e seleção (retangular e máscara), máxima 1.

Tempo por evento, só o motor (`brush_cost_probe 6000 8`, a sonda agora mede também pela placa,
devolvendo os pixels a cada evento):

| Pincel | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| Borrão de Óleo, processador | 8,2 ms | 73,0 ms | 608,2 ms |
| Borrão de Óleo, placa | 1,9 ms | 4,8 ms | 44,8 ms |
| Óleo Real, processador | 8,2 ms | 68,6 ms | 591,0 ms |
| Óleo Real, placa | 0,7 ms | 3,4 ms | 43,4 ms |

A soma da ponta custa ~1,2 ms por evento (a diferença para o Óleo Real), visível nos tamanhos
pequenos. Próximos da ordem medida (§3.4): Borrão/Smudge (dedo sem mistura), Pincel de Tinta,
Desfoque.

### 3.7 Borrão / Smudge (dedo sem mistura) pela placa (2026-12-21)

`DabFeature::SmudgePlain`: o dedo que no processador usa o `SmudgeAccumulator` (cor pré-multiplicada
em sRGB, sem espaço de mistura). Entrou como um modo dos mesmos dois programas (`plain_ink`): a
absorção soma a cor pré-multiplicada e o depósito segue `ApplySmudgePixel`, com a trava de
transparência dele. Patch, ponta, textura, seleção e camada residente são os mesmos do dedo com
mistura. O motor pede com `MixPatchAbsorb::plain`.

Diferença para o processador (`GpuDab`): 120 / 420 / 2400 px, com trava e com seleção por máscara,
máxima 1 nível. O teste passou a comparar só o alfa nos pixels com alfa até 2 dos dois lados: no
dedo de 2400 px, 3 pixels saíram com alfa 1 no processador e 0 na placa, e aí a cor de um lado não
tem par no outro.

Tempo por evento, só o motor (`brush_cost_probe 6000 8`):

| Borrão / Smudge | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| processador | 4,8 ms | 26,3 ms | 173,9 ms |
| placa | 0,9 ms | 3,1 ms | 31,1 ms |

Diferença de comportamento, sem efeito nos pixels: pela placa o motor não sabe se o patch está
vazio (traço que começa no transparente), então os ladrilhos sob o carimbo são criados mesmo que
fiquem transparentes; no processador esse carimbo é pulado.

### 3.8 Pincel de Tinta (pincel que carrega tinta) pela placa (2026-12-21)

`DabFeature::CarryInk`. Não pediu programa novo: no motor o pincel que carrega tinta usa o mesmo
patch de mistura e o mesmo depósito do dedo (`BrushTileStamper::StampBatch` dá prioridade ao patch),
só com a carga vindo de `ink_charge`, e o caminho acelerado de `AbsorbInkPatch` já a calculava.
O que mudou foi a descrição do traço: `ModeFeature` devolve `CarryInk` quando o pincel carrega
tinta, em vez do bit do modo (Cor, Pincel ou Aquarela), porque nesses traços o modo não escolhe a
conta. Sem isso a placa teria de declarar "modo Cor" inteiro para aceitar só este caso.

Diferença para o processador (`GpuDab`): 120 / 420 px nos três modos e com trava de transparência,
média até 0,004, máxima 2 níveis.

| Pincel de Tinta | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| processador | 1,9 ms | 10,7 ms | 95,2 ms |
| placa | 0,3 ms | 1,7 ms | 23,8 ms |

Fora da placa, dos pincéis de fábrica com custo alto: Desfoque (modo próprio, lê os vizinhos),
Renda (fita) e Cerdas (cada cerda é um carimbo do modo Cor com cor própria).

### 3.9 Pincelada em segundo plano e a placa (2026-12-21)

Achado no uso real: com as duas opções ligadas (Preferências → entrada, "pincelada em segundo
plano", e a placa nas ferramentas), o traço de pigmento ia para o trabalhador, que pinta pelo
processador numa cópia do documento e nunca oferece o traço à placa. Sintoma no log: `Carimbo: CPU
(aguardando o traço)` a sessão inteira e ~7 ms por carimbo a 1500 px, com o traço terminando
depois de a caneta soltar.

Regra nova (`CanvasStrokeHandler::WorkerStrokeAllowed`): o traço que a placa aceita (requisitos
todos nas capacidades) não vai para o trabalhador. O que ela não aceita (tinta molhada, cerdas…)
continua indo. Se a placa recusar na hora (memória de vídeo, por exemplo), o traço segue pelo
processador no caminho de sempre, não pelo trabalhador. Prova: `GpuResidentUi`, teste 3.

### 3.10 Teto da vista: de 1024 para 2048 ladrilhos (2026-12-21)

No uso real, a folha 9999×9999 inteira na janela tem 1600 ladrilhos e a vista voltava para o
processador (`1600 ladrilhos visíveis, acima do teto de 1024`). O teto subiu para 2048 (512 MB de
textura, 683 MB com os níveis reduzidos). `view_bench_probe 9999 9999` (a sonda agora aceita o
tamanho da folha), mediana de 9, duas rodadas:

| Cena (folha 9999²) | processador | placa |
|---|---|---|
| 1920×1080, folha inteira | 13,9–15,9 ms | 1,5–1,7 ms |
| 2560×1440, folha inteira | 20,0–21,5 ms | 2,2 ms |
| 3840×2160, 100% girada | 25,0–27,2 ms | 3,5–3,6 ms |

Primeira vista (contexto e envio dos 1600 ladrilhos): 96–110 ms, uma vez.

Diferença de imagem com a folha inteira (zoom de ~10%): média 0,6–0,8 nível, máxima 141–145. A
máxima vem do filtro de redução (o processador e a placa reduzem 10× de formas diferentes) sobre o
padrão ondulado de alta frequência da sonda. Não foi conferida a olho num desenho de verdade.

O teto continua existindo porque o documento vai a 100000 px de lado; acima de 2048 ladrilhos
visíveis seria preciso desenhar de uma versão reduzida da folha, não ladrilho a ladrilho. Ele foi
depois substituído pelo **teto único de memória de vídeo** (§3.12), compartilhado com o carimbo.

### 3.11 Desfoque pela placa e o log do traço (2026-12-21)

`DabFeature::ModeBlur`. O Desfoque não usa patch: cada pixel vai em direção à média dele com os
quatro vizinhos. Entrou como um modo do programa de depósito (`blur_mode`,
`gpu_dab_blur_shader.hpp`), com a cópia do destino levando um pixel a mais de cada lado. As
constantes do desfoque saíram de `brush_tile_stamper_fx.cpp` para `brush/color_math.hpp`.

**Não é a mesma conta, por construção.** No processador o carimbo percorre os pixels em ordem,
ladrilho a ladrilho, e cada pixel já lê os vizinhos de cima e da esquerda alterados no mesmo
carimbo. A placa lê todos como estavam antes do carimbo. Uma segunda diferença: no processador o
vizinho que cairia num ladrilho que não existe vale o próprio pixel; na placa ele vale
transparente. Por isso a tolerância do Desfoque no `GpuDab` é própria (média < 0,2, máxima ≤ 8),
mais larga que a dos outros pincéis.

Medido (`GpuDab`, 120 / 420 / 2400 px, com trava e com seleção por máscara): média 0,06–0,09,
máxima 4–5. A borda com ladrilho que nunca existiu é exercitada pelo **Teste 9** do `GpuDab`
(folha 512² com um só ladrilho pintado): média 0,27, máxima 4 em 1760 pixels; o teto próprio é 0,5
de média e 8 de máxima.

| Desfoque (`brush_cost_probe 6000 8`) | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| processador | 9,7 ms | 59,1 ms | 636,7 ms |
| placa | 0,3 ms | 1,4 ms | 23,3 ms |

**Log.** A linha "Traço finalizado" passou a dizer quanto do tempo foi do motor e quem pintou:
`150 dabs em 1065.9ms, 310.2ms pintando pela placa (tiles modificados: 101)`. "em" continua sendo
o relógio do traço inteiro, com a mão e a tela.

### 3.12 Teto único de memória de vídeo (2026-12-21)

Antes cada frente tinha o seu teto: a vista parava em 2048 ladrilhos (683 MB com os níveis
reduzidos) e cada sessão de camada confiava em 1536 MB, sem olhar a outra. Numa folha 9999×9999
com pincel de 5000 px a vista (~683 MB), a camada (~400 MB), o patch e a máscara (~100 MB) somavam
perto de 2 GB; numa placa de 512 MB como a Radeon 610M isso não cabe.

- `Gpu::Context` lê a memória total da placa ao criar o contexto: `GL_NVX_gpu_memory_info`
  (memória dedicada; vale para AMD e NVIDIA nesta máquina) e, não havendo, `GL_ATI_meminfo`
  (memória livre no nascimento); sem nenhuma extensão, usa 1536 MB como teto conservador. Guarda
  **3/4** do valor lido (reserva para o driver/sistema) em `MemoryBudgetBytes()`.
- `Gpu::Settings::TextureBytes(Front)` e `TextureBytesInUse()` são a contabilidade única das duas
  frentes. A vista confere, antes de criar o alvo e enviar os ladrilhos que ainda faltam, se
  `vista + carimbo` cabe no orçamento; a `LayerSession::Begin` confere
  `camada + ferramenta + vista + vista residente` contra o mesmo número. Quem não cabe registra o
  motivo em MB e fica no processador (o carimbo cai no caminho de sempre, inclusive com a pincelada
  em segundo plano ligada).
- `SelectionMask::Prepare` solta a textura de máscara quando a seleção deixa de ser por máscara
  (retangular/nula), para não segurar memória antiga.
- Prova: `GpuStatus` simula o carimbo ocupando tudo e vê a vista voltar ao processador com motivo
  do teto único; `GpuDab` (Teste 10) simula a vista ocupando tudo e vê o carimbo recusar o traço.
  A suíte da placa (14 entradas, incluindo `GpuDab`, `GpuResidentUi`, `GpuStatus`, `GpuDevices` e
  as `.Gpu`) passa inteira com `DRI_PRIME=pci-0000_0e_00_0` na Radeon 610M (512 MB dedicada,
  orçamento 384 MB).

### 3.13 Teto e memória livre (2026-12-21)

O teto de §3.12 usava só a memória **total** da placa, lida uma vez. Medido nesta máquina
(`glxinfo -B`): a RX 9070 XT informa 16384 MB dedicados, mas com outra coisa aberta só 8240 MB
estavam livres; o teto de 12288 MB passava do que havia. O teto agora é
`Gpu::MemoryBudget(total, livre_agora, segurado)`:

- o menor entre **3/4 do total** e **o que o DRAW segura + o que está livre agora**;
- a memória livre é relida a cada conferência (`GL_NVX_gpu_memory_info`, "current available";
  ou `GL_ATI_meminfo`), porque outro programa pode ocupar ou soltar memória a qualquer momento;
- "o que o DRAW segura" é o **maior** total que as duas frentes já seguraram na sessão
  (`Gpu::Settings::MostTextureBytesHeld`), não o do instante.

O terceiro ponto veio de duas tentativas que falharam na Radeon 610M. Com o valor do instante, o
segundo traço seguido era recusado: o driver guarda por um tempo a memória das texturas soltas
para reaproveitar, e nesse intervalo ela não aparece como livre nem é mais contada pelo DRAW. Uma
reserva extra de 3/4 sobre o livre também foi tentada e retirada: encolhia o teto até numa placa
vazia (360 MB em vez de 384 MB na integrada).

Limite conhecido: usar o maior valor já segurado superestima o teto depois que o driver devolve a
memória de verdade, em até esse mesmo valor. Fica sempre abaixo dos 3/4 do total.

Prova: `GpuStatus`, teste 4 (a conta, com os números das duas placas); a suíte inteira na RX
(72/72) e as 14 entradas da placa na Radeon 610M com `DRI_PRIME=pci-0000_0e_00_0`.

### 3.14 Vazamento de texturas da vista (2026-12-22)

Achado no uso real (folha 9999×10809, Aquarela de 5000 px pelo processador, vista afastada): a
vista pela placa foi a ~12 GB, bateu no teto único e ficou presa — não desenhava, não soltava nada
e ainda impedia o carimbo de usar a placa (`a vista já segura 11719 MB`).

Causa: a vista guardava uma textura por **chave de QImage**. A chave muda a cada repintura do
ladrilho, então num traço pesado pelo processador cada quadro criava centenas de texturas novas, e
as antigas só saíam 120 quadros depois — e nem isso quando a vista recusava, porque o contador de
quadros só andava quando ela desenhava. O defeito é anterior ao teto único; o teto o tornou visível.

Correção (`ui/canvas/gpu_tile_textures.{hpp,cpp}`, classe `GpuTileTextures`):

- uma textura por **posição de ladrilho**; quando o ladrilho muda, a mesma textura recebe a imagem
  nova (`glTexSubImage2D`). A vista não segura mais texturas que posições que mostrou;
- antes de recusar por memória, solta o que não está à vista (`DropUnused`); se ainda assim não
  couber, devolve tudo (`DropAll`) em vez de ficar segurando;
- o motivo da recusa não leva mais números que mudam a cada quadro (enchiam o log com centenas de
  linhas iguais).

Prova: `GpuStatus`, teste 2 — cinco rodadas com todos os ladrilhos repintados deixam a memória da
vista igual, e a vista recusada devolve o que segurava. `view_bench_probe 9999 9999` sem mudança
(1,9 / 2,3 ms com a folha inteira).

### 3.15 Modos de pintura pela placa (2026-12-22)

`DabFeature::ModeColor`, `ModeBrush`, `ModeWaterColor`, `ModeMarker`: a conta de `ApplyInkPixel`
em GLSL (`gpu_dab_paint_shader.hpp`), que com a mistura Regular coincide com
`BlendColorPixelReference` e `ApplyMarkerPixel`. Não usa patch.

**Só com mistura de pigmento ou perceptual.** A medição decidiu (`brush_cost_probe 6000 8`, ms por
evento em 600 / 1500 / 5000 px; "placa" devolve os pixels a cada evento):

| Pincel de fábrica | mistura comum, processador | mistura comum, placa | pigmento, processador | pigmento, placa |
|---|---|---|---|---|
| Caneta | 0,7 / 2,1 / 9,5 | 0,2 / 1,8 / 24,2 | 0,5 / 3,2 / 27,1 | 0,3 / 1,7 / 24,1 |
| Aerógrafo | 0,8 / 2,6 / 15,7 | 0,3 / 1,6 / 22,5 | 1,2 / 7,5 / 76,4 | 0,2 / 1,7 / 25,0 |
| Pincel Óleo | 0,8 / 2,7 / 13,5 | 0,4 / 1,8 / 22,8 | 0,8 / 4,8 / 42,9 | 0,4 / 1,6 / 24,4 |
| Aquarela | 0,8 / 2,5 / 15,8 | — | 1,2 / 7,2 / 67,1 | 0,5 / 1,8 / 21,6 |
| Marcador | 0,9 / 2,6 / 16,6 | — | 1,2 / 7,3 / 67,4 | 0,3 / 1,5 / 24,2 |

Com a mistura comum o processador já é rápido e em 5000 px ganha da placa nesta sonda; o
acelerador recusa esses traços em `BeginStroke` (`modo de pintura sem mistura de pigmento: o
processador é mais rápido`). A Borracha ficou de fora pelo mesmo motivo. No uso real, o Aquarela
com pigmento em 5000 px custava 70–85 ms por carimbo no processador.

**Pegar tinta da tela.** O Pincel e a Aquarela leem o pixel sob a ponta a cada carimbo
(`UpdateDabInkDynamics`), e pela placa os ladrilhos podem estar atrasados. O motor pergunta ao
acelerador (`DabAccelerator::ReadPixel`), que copia o pixel para uma textura de 1×1 e lê dela.
Ler direto da textura da camada foi a primeira tentativa e tinha um efeito colateral medido:
depois de um traço assim, **todos** os traços seguintes pela placa ficavam ~5 ms mais lentos por
evento (Pincel Chato 0,3 → 5,4 ms em 600 px, logo depois do Pincel Óleo). Com a cópia de 1×1 o
efeito some (0,3 ms). A causa provável é o driver passar a tratar a textura grande como lida pelo
processador; não foi investigada além da medição.

Diferença para o processador (`GpuDab`, teste 11): 4 pincéis × pigmento e perceptual, aquarela de
2400 px, trava de transparência e seleção — máxima 2 níveis.

### 3.16 O que fica na placa entre traços, e a devolução (2026-12-22)

As camadas do documento **não** vão para a placa uma a uma: ficam na memória do sistema. Na placa
ficam (a) os ladrilhos compostos à vista (§3.14), (b) a camada em que se pinta, durante o traço,
e (c) o resumo de baixo/cima dos ladrilhos tocados, também só durante o traço.

O que sobrava depois do traço era do carimbo: a textura da camada (folha × 4 bytes), a cópia de
trecho (até o lado do maior carimbo ao quadrado × 4) e a máscara da seleção, guardadas "para o
próximo traço" sem prazo. No uso real: `o carimbo segura 526 MB`, contando contra a vista.

- **Por ociosidade:** 5 s depois do fim do traço sem outro começar, o carimbo devolve tudo
  (`GpuDabAccelerator::ReleaseIdleMemory`, `gpu_dab_idle.cpp`; `LayerSession::ReleaseIdle`,
  `SelectionMask::Drop`).
- **A pedido:** quem guarda memória "para depois" registra como devolvê-la
  (`Gpu::Context::AddReclaimer`); a vista chama `Gpu::Context::ReclaimIdle()` antes de desistir da
  placa por falta de espaço. Uma frente não conhece a outra.

Por que não devolver ao fim de cada traço: preparar a camada de novo custa no começo do traço.
`brush_cost_probe 9999 8 comum "Óleo Real"` (a sonda agora mede começo e fim do traço): primeiro
traço na folha, 38–50 ms de começo; traços seguintes com a camada guardada, 8–9 ms. Depois da
mudança os números são os mesmos (41–48 ms / 8,5–9,0 ms), porque traços seguidos continuam
reaproveitando.

Prova: `GpuDab`, teste 12 (devolvida, a camada sai da conta; o traço seguinte dá o mesmo
documento; `ReclaimIdle` faz o mesmo sem conhecer o carimbo). O disparo do relógio de 5 s não
tem teste: só a função que ele chama.

---

## 4. Arquitetura alvo

### 4.1 Camadas

```
engine (core/, brush/, render/ — sem Qt)
  RenderBackend        interface + Capabilities + Status
  CPUBackend           implementation padrão (código de hoje)
       ▲ implementado por
ui/ (draw_ui)
  GpuBackend           vista, composição, carimbo, liquify
  GpuContext           UM contexto/surface/funções/shaders/texturas/FBO
  GpuDispatcher        preferência + capacidade → escolhe backend; registra motivo
  ui/qt_bridge/        adaptadores de TileSurface (fronteira já existente)
```

Nada disso entra em `core/`, `brush/`, `render/` ou `io/` com `<Q*>`. A fronteira é a mesma de
sempre: o motor decide *o quê* e chama a interface; `ui/` decide *como* e *onde*.

### 4.2 `RenderBackend` (no motor, generalizando `DabAccelerator`)

Responsabilidades, não assinatura fixa (a assinatura se decide no passo P2):

- `Capabilities()` — bitmask: modo do pincel, espaço de mistura, ponta, textura, seleção, máscara,
  simetria, sala, thread. **Ausência = não suportado = CPU.** Nunca o motor adivinha.
- `BeginFrame()` / `BeginStroke()` — aceita ou recusa a operação inteira antes do primeiro pixel.
- `Composite(...)`, `Stamp(...)`, `Present(...)` — as três cargas de trabalho (A2, A3/A5, A1/A6).
- `Flush()` / `EndStroke()` — devolução de pixels e liberação de recursos.
- `Status()` — backend escolhido, motivo de recusa, limites atingidos.

O `DabAccelerator` atual (`brush/dab_accelerator.hpp`) já é esse padrão para carimbo; P2 apenas o
generaliza, sem mover a implementação para dentro do motor.

### 4.3 `GpuContext` (em `ui/gpu/`)

Um dono para `QOpenGLContext`, `QOffscreenSurface`, `QOpenGLExtraFunctions`, cache de programas,
cache de texturas por `Tile::Revision()`, pool de FBO, `Uniforms`, quad, verificação de limite e
tratamento de erro. `canvas_gpu_state.cpp` e `gpu_dab_gl.cpp` passam a ser clientes. Um só
objeto de processo, uma só decisão de "há OpenGL 3.3?", um só ponto de destruição.

### 4.4 `GpuDispatcher` e capacidades

Um lugar lê `GpuSettings` (`view`, `stamp`, `composite`), negocia `Capabilities`, escolhe o backend
por operação e registra a decisão. Apaga os quatro `if` espalhados (D3) e a lista manual de
exclusões (D4). Novo recurso do pincel entra com `Capability` desligada até alguém implementar e
testar o suporte — falha segura, sem pixel errado.

### 4.5 Constantes e contrato de pixel

- `MixSpaceConstants` (`brush/color_mix.hpp:26-33`) é o precedente: constantes C++ `constexpr` com
  nome viram `uniform` ou GLSL gerado. Estender a sRGB, dither e `Quantize` elimina o espelho manual
  (D5) e faz o gate G7 **cair**, não subir.
- ADR-001 continua valendo: straight no documento, premultiplied só na fronteira. A camada na placa
  é fronteira; decidir em ADR de GPU se ela é 8 bits + dither ou 16 bits durante o traço, e o que
  acontece quando a CPU escreve nela.
- Trocar o `set<TileKey>` por `map<TileKey, revisão>` em `UploadTiles` (D7).

### 4.6 Observabilidade e medição

- `GpuStatus` no log e no HUD (`CanvasPerfMonitor`): backend ativo por fase, motivo de fallback,
  ladrilhos enviados, bytes de textura, readbacks.
- Um `gpu_bench_probe` com modos `--view`, `--stamp`, `--composite` e `--liquify`, mediana de N
  fixa, mesmo cenário e mesma máquina, saída comparável (D8). Substitui os três medidores atuais. `stroke_window_probe` (o traço pela
  tela de verdade, com o tempo separado em motor, compor e pintar) é o que mede o que a mão sente.
- Fonte única de verdade para a contagem de testes; hoje há quatro números diferentes (§2).

---

## 5. Ordem de progressão

Cada passo é reversível, compila e passa antes do próximo. "Classe" segue
[`05-sem-regressao.md`](../.agentes/regras/05-sem-regressao.md).

| Passo | Objetivo | Classe | Risco | Gate de saída |
|---|---|---|---|---|
| **P0** ✅ | Extrair `GpuContext` comum (entregue 2026-12-21) | 1 (interna) | baixo | build + `GpuView` + `GpuDab`; nenhum pixel muda |
| **P1** ✅ | Unificar settings, status e log de fallback (entregue 2026-12-21) | 2 (aditiva) | baixo | mesmas duas opções do usuário; `UserSettings` + `GpuView` + `GpuDab` + `GpuStatus` |
| **P2** ✅ | `Capabilities` do carimbo (entregue 2026-12-21; `RenderBackend` para composição e vista fica para P3/P4) | 2 (aditiva) | médio | padrão continua CPU; todos os testes exatos passam |
| **P3** ◐ | F64b — canvas como superfície da GPU, sem readback. O ganho que justificava o passo saiu pela camada residente (§3.2), sem trocar a base da tela; resta só a leitura da janela (1–8 MB por evento) | 3/4 | alto | antes/depois medido; suíte completa + entradas `.Gpu` |
| **P4** ◐ | F64c — composição na placa. Feita só para o sanduíche da camada residente (§3.2), com o de baixo e o de cima vindos do compositor de sempre; a pilha inteira na placa continua por fazer e, pela §3.1, rende pouco | 3 | alto | um compositor (G6 = 1); modos exatos ou tolerância declarada |
| **P5** | Estender carimbo (Cor, dedo regular, Pincel) + sincronização por revisão | 3 | médio | `GpuDab` ampliado; simetria/coop sem textura velha |
| **P6** | Liquify e/ou blend por linha na placa | 3 | médio | `LiquifyUi`, `BlendRowModes`, antes/depois |
| **P7** | Verificação final e documentação | 2 | baixo | Windows/Wine, olho nu, placa integrada; docs consistentes |

### P0 — Extrair `GpuContext` comum

Criar `Program/src/ui/gpu/gpu_context.{hpp,cpp}`. Mover para lá: criação do contexto 3.3, surface,
`extraFunctions`, constantes GL, `Compile`/`BuildProgram`, `Uniforms`, `MakeTexture`,
`MakeTarget`, quad e a checagem "há OpenGL?". `canvas_gpu_state.cpp` e `gpu_dab_gl.cpp` viram
clientes, mantendo as assinaturas públicas de `RenderViewWithGpu` e `GlHost` se isso reduzir o diff.

- **Verificar:** `nice -n 19 ninja -j4 -C build/Desktop_Debug`; `ctest -R 'GpuView|GpuDab'`; comparar
  as imagens antes/depois com o mesmo cenário (devem ser idênticas).
- **Não fazer junto:** mudar filtro, resolver fallback silencioso ou mexer em preferências.
- **Entregue (2026-12-21):** `Gpu::Context` único com `Shared()` (validade por `qAddPostRoutine`),
  `MakeCurrent` normalizando blend/scissor/pixel store, `Uniforms` comum e `GpuDab` reduzido a
  shaders + dados próprios. `gpu_dab_gl.{hpp,cpp}` removido; `gpu_context.{hpp,cpp}` no CMake.
  **Medido:** build limpo; `GpuView` e `GpuDab` byte a byte iguais ao baseline salvo antes da
  refatoração; suíte completa 69/69 (81,7 s); G3 = 0, G6 = 1, G7 = 1163 (sem crescimento).

### P1 — Unificar settings, status e log

Uma `GpuSettings` lida uma vez ( mantendo `gpu_view` e `gpu_stamp` no `settings.bin` por
compatibilidade de formato), um único ponto de env vars, um `GpuStatus` com backend/motivo e uma
linha de log por decisão. `CanvasPerfMonitor` passa a mostrar o backend ativo.

**Entregue (2026-12-21):** `Gpu::Settings` (`ui/gpu/gpu_status.{hpp,cpp}`) recebe as duas
preferências numa chamada (`Configure`), é o único lugar que lê `DRAW_GPU_VIEW`/`DRAW_GPU_STAMP`
(uma vez por processo) e guarda, por frente, backend e motivo. `CanvasGpuView::IsEnabled` e
`GpuDabAccelerator::IsEnabled` viraram fachadas dele. O log (`[GPU]`) só ganha linha quando a decisão
muda; o HUD mostra backend, os dois motivos e os contadores. Defaults e bytes do `settings.bin`
seguem iguais.

O que cada motivo cobre (cada volta ao processador tem o seu; nenhum é genérico):

| Frente | Motivo | Quem decide |
|---|---|---|
| Vista | `desligada`; `vista em preto e branco`; `papel transparente`; `zoom de 100% ou mais, sem giro` | `WhyNotGpu`/`StaysOnCpu` em `canvas_gpu_view.cpp` |
| Vista | `vista pede X MB e o carimbo segura Y MB, acima do teto único de Z MB da placa`; `OpenGL de mesa indisponível`; `a placa recusou o alvo de desenho`; formato inesperado de imagem ou ladrilho | `GpuState::Refuse` em `canvas_gpu_state.cpp` |
| Carimbo | `desligado`; `simetria ligada`; `dentro de uma sala` | `CanvasStrokeHandler::PrepareStrokeTarget` |
| Carimbo | `pincel fora do acelerador (só o dedo com mistura)`; `recurso do pincel fora do acelerador`; `pintando a máscara`; `transparência travada`; `seleção ativa` | o motor (`WhyNotAccelerated` em `brush_engine_stamp.cpp`) avisa por `DabAccelerator::StrokeDeclined(DabDecline)` |
| Carimbo | `operação fora da thread da interface`; `OpenGL de mesa indisponível`; folha ou ferramenta acima do limite de textura; `a operação pede X MB de memória de vídeo (a vista já segura Y MB), acima do teto único de Z MB da placa`; programas que não compilaram; textura da camada recusada | `Gpu::LayerSession::Begin` (limites da placa) e `GpuDabAccelerator::BeginStroke` (programas) |

Contadores (`Gpu::Status`, última linha do HUD): ladrilhos enviados pela vista e pelo carimbo,
bytes lidos de volta e memória de vídeo que cada frente segura. Backend e motivo ficam atrás de
uma trava e os contadores são atômicos, porque o carimbo recusa o traço de outra thread e registra
o motivo de lá.

Antes desta entrega o estado do carimbo só mudava dentro do `BeginStroke` do acelerador: um traço
recusado pelo motor (caneta, seleção, simetria...) deixava o HUD mostrando "ativo" do traço anterior.

**Medido:** `GpuStatus` (novo, 3 provas) passa; suíte completa e gates no relatório da entrega. A
"falha basal" do `SettingsUi` em `TestLegacyMigration` anotada durante a implementação **não se
reproduziu**: `SettingsUi` passou na linha de base (69/69) tirada antes de qualquer edição do P1.

**Fora do P1 (fica para o P2):** os motivos são texto, não um tipo; `WhyNotAccelerated` ainda
enumera à mão o que o acelerador não faz (D4). O P2 troca isso por `Capabilities` declaradas pelo
backend, e `DabDecline` vira o que sobra depois da negociação.

- **Verificar:** `UserSettings`, `GpuView`, `GpuDab`; round-trip do `settings.bin` intacto.
- **Não fazer junto:** mudar defaults ou o formato do apêndice `DRAWDSP1` (seria classe 4).

### P2 — `RenderBackend` + capacidades

Generalizar `DabAccelerator` sem trazer Qt para o motor. Toda operação pergunta `Capabilities`
antes de começar; ausência = CPU. O filtro `StrokeFitsAccelerator` passa a consultar o backend em vez
de enumerar recursos.

- **Verificar:** suíte `BrushStrokeEngine`, `GpuDab`, todos os goldens; nenhuma imagem muda.
- **Por que antes da F64b:** é o que impede a F64c de virar um terceiro caminho de composição.

**Entregue (2026-12-21), para o carimbo:**

- `brush/dab_capabilities.{hpp,cpp}` (motor, sem Qt): `DabFeature` é a lista de tudo que um traço
  pode exigir de quem faz a conta por pixel (28 itens: modo, espaço de mistura, ponta, textura,
  extras do pincel, alvo e contexto). `StrokeRequirements` calcula o que o traço que vai começar
  usa; `FirstFeatureName` dá o nome do que faltou.
- `DabAccelerator::Capabilities()` é o que o acelerador declara. `BrushEngine::BeginStrokePatches`
  faz `faltam = requisitos & ~capacidades`: vazio → oferece o traço; senão `StrokeDeclined(faltam)`.
  A lista escrita à mão (`WhyNotAccelerated`, `DabDecline`) saiu.
- Simetria e sala viraram requisitos de **contexto** (`MirroredCopies`, `RoomSession`), que a tela
  informa em `SetDabAccelerator(acelerador, contexto)`. A tela não decide mais sozinha: entrega
  sempre o acelerador e o motor negocia. Sobraram dois lugares que decidem o carimbo (motor:
  capacidades; acelerador: limites da placa) e um que decide a vista.
- `GpuDabAccelerator::Capabilities()` declara só o que o `GpuDab` prova: dedo com patch de mistura,
  perceptual, pigmento, tinta própria, ponta customizada, textura, variação por carimbo.
- Motivo no HUD/log: `fora do acelerador: <o que faltou>` (ex.: `pincel no modo Cor`,
  `mistura dentro da ponta`, `seleção ativa`, `simetria ligada`).
- Teste `DabCapabilities` (motor, conjunto `BrushStrokeEngine`), com acelerador de mentira:
  sem nada declarado os 16 pincéis de fábrica ficam no processador com o documento idêntico;
  cada recurso usado vira requisito; o traço só é oferecido quando nada falta; todo item tem nome.

**Como levar um pincel novo para a placa (P5):** implementar no shader, acrescentar o `DabFeature`
em `GpuDabAccelerator::Capabilities()` e uma linha no `GpuDab` que o prove. Sem as três coisas o
traço continua no processador.

**Limite que continua:** `StrokeRequirements` ainda é escrito à mão, mas um campo novo em
`BrushParams` **quebra a compilação** em `CheckBrushParamsInventory` (`dab_capabilities.cpp`): o
compilador obriga a decidir ali se ele vira `DabFeature` (e a prova em `DabCapabilities`/`GpuDab`).
O que mudou é que existe **um** lugar para isso, do lado do motor, e não uma lista de exclusões do
lado de quem acelera.

**Deixado de fora de propósito:** uma interface `RenderBackend` com `Composite` e `Present`. Hoje
não existe segunda implementação de composição nem de vista para caber nela; a assinatura sai junto
com o P3 (vista sem leitura de volta) e o P4 (composição), quando houver código real dos dois lados.

### P3 — F64b (canvas como superfície da GPU)

O canvas passa a ser desenhado diretamente na superfície da placa; sobreposições (contorno,
seleção, cursores, HUD) vão por cima. Fim do `glReadPixels` da vista e da repintura dupla com
filtros diferentes. Mexe na base do `CanvasWidget` e em todo teste que lê a tela — classe 3/4,
precisa de aprovação explícita se algum contrato público mudar.

- **Medir antes/depois:** `view_bench_probe` (ou o probe unificado), mesmos cenários da tabela §1.2,
  mais a janela de verdade (que hoje não está medida).
- **Verificar:** suíte completa + as 10 entradas `.Gpu` + `StrokeRepaint` (que hoje falhava 50%
  quando os filtros divergiam).

### P4 — F64c (composição na placa)

Compor os ladrilhos na placa, com a camada residente. Atenção: I6/G6 — a implementação GPU é o
*mesmo* `Renderer::CompositeRect`, não um segundo compositor. Modos de conta inteira podem ser
exatos; os outros precisam de teste por tolerância registrado.

- **Verificar:** `TileComposite`, `CompositorLayers`, `BlendRowNormal`, `BlendRowModes`, golden.
- **Gate:** nenhum segundo `void Renderer::CompositeRect` (G6 continua com uma linha).

### P5 — Estender carimbo

Ordem sugerida: modo Cor → dedo regular → Pincel/aquarela. Antes disso, resolver o contrato de
pixel: 8 bits + dither idêntico ao do motor, ou 16 bits durante o traço (a sonda mostrou que sem
isso o erro se acumula). Trocar `set<TileKey>` por `map<TileKey, revision>`; habilitar simetria e
sala quando a sincronização estiver provada. Traço em segundo plano continua fora até haver
contexto por thread.

- **Verificar:** ampliar `GpuDab` com os novos pincéis e comparar por tolerância documentada;
  `CoopSymmetry`, `HeavyStrokePresent`, `StrokeWorkerUi` continuam no CPU.

### P6 — Liquify / blend por linha

Começar por `WarpRows` (`liquify_warp.cpp:165-191`): campo linear contíguo, saída por tile, sem
dependência entre pixels. Depois `BlendLayerRow` (`blend_row.hpp:25-47`) como fragment shader por
tile, respeitando a ordem exata das contas float de `BlendMath` (`core/effects/blend_modes.hpp:23-354`).

### P7 — Verificação e documentação

Conferir na janela (borda da folha girada, emendas, linework fino), no Wine e numa máquina com
placa integrada. Atualizar o ROADMAP, `done.md`, contagem de testes em `AGENTS.md`, `.agentes/AGENTS.md`,
`docs/MODULES_AND_TESTING.md` e este arquivo. Escrever o ADR de GPU com as decisões de P3–P5.

---

## 6. Verificação e relatório

Comandos da ficha (leves, como pedido pelo usuário em 2026-12-09):

```bash
cmake -B build/Desktop_Debug -G Ninja -S .
nice -n 19 ninja -j4 -C build/Desktop_Debug
QT_QPA_PLATFORM=offscreen nice -n 19 ctest --test-dir build/Desktop_Debug -j2
ctest --test-dir build/Desktop_Debug -R '\.Gpu$'      # só as variantes da placa
./build/Desktop_Debug/test_suite_ui GpuDab              # um teste do grupo
```

Gates que este trabalho mexe, e o que esperar:

- **G3** — `grep -rln '#include <Q' Program/src/{core,brush,render,io}`: continua **vazio**.
- **G6** — `grep -rn 'void Renderer::CompositeRect' Program/src/render/renderer.cpp`: **uma** linha.
- **G7** — literais fracionários por camada: não crescer; a meta é **cair** ao remover o espelho GLSL.
- **G5** — nenhum `.cpp`/`.hpp` acima de 400 linhas; `gpu_dab_shaders.hpp` já tem 258.
- **GoldenReplay** — byte a bit igual no CPU; GPU nunca entra nesse teste.

Relatório de cada entrega, no formato de
[`.agentes/AGENTS.md` §5](../.agentes/AGENTS.md): `Changed`, `Class`, `Hooks`, `Baseline`,
`Verified`, `Not verified`, `Limitations`.

---

## 7. Riscos e pendências

- **Resultado GPU ≠ CPU:** 1–2 níveis de diferença no carimbo; filtro de escala diferente na vista.
  Tolerância precisa estar escrita em cada teste, nunca afrouxada para ficar verde.
- **Memória de vídeo:** textura da folha (4 bytes/pixel) viva entre traços, mais caixa do carimbo e
  patch; todas as frentes dividem o teto único lido da placa (§3.12) e o limite de textura da placa.
- **Desfazer:** todo ladrilho tocado conta como alterado; a poda real ainda não foi feita.
- **Fallback silencioso:** resolvido no P1 para o log e o HUD de desempenho. Ainda não há aviso na
  interface para quem não abre o HUD.
- **Placa integrada / Windows:** não testados; dois contextos offscreen duplicam a superfície de risco.
- **Documentação:** quatro contagens de testes diferentes; `done.md` sem F64; nenhum ADR de GPU.
- **Fora deste documento:** este arquivo não está linkado a partir de `docs/index.html` nem do
  `README.md` — pode ser acrescentado depois, em passo separado.

---

## 8. Referências

- [`.agentes/ROADMAP.md` — F64](../.agentes/ROADMAP.md) (inventário, medições e pendências originais)
- [`.agentes/adr/001-layout-alfa-straight-premultiplied.md`](../.agentes/adr/001-layout-alfa-straight-premultiplied.md) — contrato de alfa
- [`.agentes/adr/002-tinta-molhada.md`](../.agentes/adr/002-tinta-molhada.md) — umidade por contador de traços, não relógio
- [`.agentes/agentes/03-determinismo-replay.md`](../.agentes/agentes/03-determinismo-replay.md) — por que GPU é opt-in
- [`.agentes/agentes/04-compositor-cache.md`](../.agentes/agentes/04-compositor-cache.md) — um compositor, cache por ladrilho
- [`.agentes/agentes/06-fronteiras-engine-ui.md`](../.agentes/agentes/06-fronteiras-engine-ui.md) — G3 e a seta `ui → tools → brush → core`
- [`.agentes/agentes/07-observabilidade-performance.md`](../.agentes/agentes/07-observabilidade-performance.md) — o que é medição válida
- [`.agentes/regras/05-sem-regressao.md`](../.agentes/regras/05-sem-regressao.md) — classes 1–4 e verificação em camadas
- [`docs/ARCHITECTURE.md`](ARCHITECTURE.md) — mapa dos módulos
