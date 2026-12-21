# GPU no DRAW — estado, dívidas e ordem de progressão

> Guia de manutenção da F64 ("placa de vídeo"). Complementa
> [`.agentes/ROADMAP.md`](../.agentes/ROADMAP.md) (o **quando**) e
> [`.agentes/AGENTS.md`](../.agentes/AGENTS.md) (o **como**/invioláveis). Aqui está o **como manter**:
> inventário, dívidas, alvo arquitetural e passos, com arquivos e números de linha.
> Revisão feita em 2026-12-21 sobre o commit `c4fc367` (F64a + primeira versão da F64d).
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
| **F64a — vista pela placa** (BETA, desligada de fábrica) | `Program/src/ui/canvas/canvas_gpu_view.{hpp,cpp}`; GL em `canvas_gpu_state.{hpp,cpp}` | Desenha fundo, papel e ladrilhos **já compostos** na imagem do cache da viewport; a imagem volta por `glReadPixels` (`canvas_gpu_state.cpp:335-337`). Entra só com zoom < 100% ou vista girada, papel opaco e em cores (`canvas_gpu_view.cpp:88-95`). Teto de 1024 ladrilhos (`canvas_gpu_state.cpp:24-26`). `DRAW_GPU_VIEW=1` força (`canvas_gpu_view.hpp:35`). |
| **F64d — carimbo pela placa** (BETA, desligado de fábrica) | interface sem Qt `Program/src/brush/dab_accelerator.hpp:30-45`; implementação em `Program/src/ui/brush_gpu/` (`gpu_dab_accelerator.{hpp,cpp}`, `gpu_dab_state.*`, `gpu_dab_gl.*`, `gpu_dab_shaders.hpp`) | Faz a conta por pixel do dedo com patch de mistura na placa. O motor continua dono de onde cai o carimbo, ladrilhos sujos e cópias de desfazer. `DRAW_GPU_STAMP=1` força (`gpu_dab_accelerator.hpp:26`). Só aceita o dedo com patch; filtro em `brush_engine_stamp.cpp:14-24`. |
| **Compositor CPU** (caminho canônico) | `Program/src/render/renderer.cpp:292` (`CompositeRect`) → `renderer_tile.cpp:123-177` → `blend_row.hpp:14-47` | Continua dono do pixel gravado, histórico, sala e exportação. Paralelo por ladrilho com até 12 workers (`renderer.hpp:37-47`). |
| **Testes** | `cmake/DrawTestSuites.cmake:84-92` (`draw_suite_gpu_variant`), `Program/tests/suite_ui.cmake:152-154`; `test_gpu_view.cpp`, `test_gpu_dab.cpp` | 10 testes de tela rodam uma segunda entrada `<Nome>.Gpu` com `DRAW_GPU_VIEW=1`; provas CPU×GPU são por tolerância. |

Não existe Vulkan, `QGraphicsScene`, `QOpenGLWidget` nem `RenderBackend`. Os dois contextos são
`QOffscreenSurface` + `QOpenGLContext` 3.3 core profile, sob `#if QT_CONFIG(opengl)` com ramo
`#else` que devolve "não desenhou" (`canvas_gpu_state.cpp:367-378`, `gpu_dab_accelerator.cpp:224-235`).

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
| **D1** | Dois contextos GL e duas implementações da mesma canalização | `canvas_gpu_state.cpp:62-99` (`GpuState`) e `gpu_dab_gl.cpp:16-44` (`GlHost`/`Uniforms`): surface, contexto, funções, constantes 3.3 (`:22-23` / `:12-13`), compilar shader (`:153` / `:16-30`), textura (`:233` / `:87-99`), FBO (`:204` / `:101-116`), quad (`:76-77` / `:118-121`) | Correção de contexto, extensão, *context lost* ou Windows/Wine precisa ser aplicada duas vezes. |
| **D2** | Dois singletons com vidas diferentes | `GpuState` é filho de `QCoreApplication` (`canvas_gpu_state.cpp:60-62`); `GpuDabAccelerator::Shared()` usa `qAddPostRoutine` (`gpu_dab_accelerator.cpp:31-45`) | Ordem de destruição e fallback não têm um dono só. |
| **D3** | Nenhum backend comum | `Renderer` é concreto (`render/renderer.hpp:56`); `TileSurface` é struct (`render/tile_pixel_convert.hpp:10-16`); `CanvasGpuView` é classe estática; única interface é `DabAccelerator` | "O que roda na GPU" é decidido em quatro lugares: `WantsGpu` (`canvas_gpu_view.cpp:88-95`), `StrokeFitsAccelerator` (`brush_engine_stamp.cpp:14-24`), preferências (`startmain_settings.cpp:141-142`) e env vars. |
| **D4** | Gate de capacidade escrito à mão | `StrokeFitsAccelerator` enumera cerdas, fita, borda, umidade, seleção, máscara, ponta animada... (`brush_engine_stamp.cpp:14-24`) | Recurso novo pode entrar na GPU e gerar pixel errado, ou ficar de fora para sempre. Padrão seguro deveria ser CPU e o backend é que declara o que aceita. |
| **D5** | A mesma matemática em C++ e GLSL | `kMixSpaceGlsl` (`gpu_dab_shaders.hpp:23-69`) usa `pow/log/exp` exatos contra tabelas em `brush/color_mix.cpp`; `DitherUnit`/`Quantize` (`:167-182`) repetem constantes do motor; textura RGBA8 premultiplicada (`gpu_dab_state.cpp:36`) contra straight no documento | Qualquer mudança no CPU exige lembrar de espelhar no shader. ROADMAP:861 já registrou 22 literais novos (G7: ui 1140 → 1163). |
| **D6** | Configuração e diagnóstico duplicados | `DisplaySettings` com `gpu_view` + `gpu_stamp` (`io/user_settings_display_io.hpp:16-22`), duas checkboxes (`preferences_dialog.cpp:62-63, 315-316`), duas env vars; `CanvasPerfMonitor` mede Dab/Composite/Paint mas não o backend (`canvas_perf_monitor.hpp:36-39`) | Fallback é silencioso; não dá para saber, no log ou no HUD, se a placa realmente entrou nem por que saiu. |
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
| **A6** | **Levantar restrições da vista** | Com a camada residente, papel transparente, preto-e-branco, o teto de 1024 ladrilhos e a borda serrilhada da vista girada deixam de ser necessários. | A1 |
| **A7** | **Conferência (fora do código)** | Olho nu, Windows/Wine e placa integrada: nada foi feito (ROADMAP:809-811, :863). Dois contextos offscreen duplicam o risco. | A1–A3 |

**Ressalva que reorganiza a prioridade:** o gargalo do acelerador atual não é o shader — é
`glReadPixels` + upload por passo (`gpu_dab_accelerator.cpp:140-145, 187-209`) somado às cópias de
256 KB por ladrilho para o desfazer (`brush_ink_dynamics.cpp:287-290`). No pincel gigante, o limite
já é banda de memória: o CPU usa até 24 threads (`brush_tile_stamper.cpp:94-103`) e 12 workers no
compositor. **Só compensa manter a camada na placa por mais tempo** — A1 é pré-requisito, não
apenas uma melhoria.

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
  fixa, mesmo cenário e mesma máquina, saída comparável (D8). Substitui os três medidores atuais.
- Fonte única de verdade para a contagem de testes; hoje há quatro números diferentes (§2).

---

## 5. Ordem de progressão

Cada passo é reversível, compila e passa antes do próximo. "Classe" segue
[`05-sem-regressao.md`](../.agentes/regras/05-sem-regressao.md).

| Passo | Objetivo | Classe | Risco | Gate de saída |
|---|---|---|---|---|
| **P0** ✅ | Extrair `GpuContext` comum (entregue 2026-12-21) | 1 (interna) | baixo | build + `GpuView` + `GpuDab`; nenhum pixel muda |
| **P1** | Unificar settings, status e log de fallback | 2 (aditiva) | baixo | mesmas duas opções do usuário; `UserSettings` + `GpuView` + `GpuDab` |
| **P2** | `RenderBackend` + `Capabilities` | 2 (aditiva) | médio | padrão continua CPU; todos os testes exatos passam |
| **P3** | F64b — canvas como superfície da GPU, sem readback | 3/4 | alto | antes/depois medido; suíte completa + entradas `.Gpu` |
| **P4** | F64c — composição na placa | 3 | alto | um compositor (G6 = 1); modos exatos ou tolerância declarada |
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

**Implementação iniciada:** `Gpu::Settings` recebe as duas preferências numa chamada, centraliza
`DRAW_GPU_VIEW`/`DRAW_GPU_STAMP` e mantém o backend/motivo atual da vista e do carimbo. O HUD mostra
backend e motivo; o log só repete quando a decisão muda. Defaults e bytes persistidos seguem iguais.
O teste `SettingsUi` continua com a falha basal em `TestLegacyMigration` (nick `Legado`); verificação
final da suíte fica pendente após essa falha preexistente.

- **Verificar:** `UserSettings`, `GpuView`, `GpuDab`; round-trip do `settings.bin` intacto.
- **Não fazer junto:** mudar defaults ou o formato do apêndice `DRAWDSP1` (seria classe 4).

### P2 — `RenderBackend` + capacidades

Generalizar `DabAccelerator` sem trazer Qt para o motor. Toda operação pergunta `Capabilities`
antes de começar; ausência = CPU. O filtro `StrokeFitsAccelerator` passa a consultar o backend em vez
de enumerar recursos.

- **Verificar:** suíte `BrushStrokeEngine`, `GpuDab`, todos os goldens; nenhuma imagem muda.
- **Por que antes da F64b:** é o que impede a F64c de virar um terceiro caminho de composição.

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
  patch; teto atual de 1,5 GB por traço e do limite de textura da placa.
- **Desfazer:** todo ladrilho tocado conta como alterado; a poda real ainda não foi feita.
- **Fallback silencioso:** sem OpenGL 3.3, ou se a criação falhar, a sessão volta ao CPU sem aviso
  (corrigido no P1).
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
