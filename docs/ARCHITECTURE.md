# Arquitetura Técnica do DRAW

## 1. Visão Geral

O **DRAW** é um estúdio de pintura digital em **C++20 + Qt 6 Widgets**, focado em traço preciso e arquitetura limpa. Roda com interface ou sem ela (`--bench`, `--profile`, `--replay`).

Para saber mais: [módulos e testes](MODULES_AND_TESTING.md), [interface](INTERFACE.md) e [temas](THEME_SYSTEM.md).

---

## 2. Pilares de Engenharia

1. **Baixa Latência de Traço**: interpolação contínua com estampagem direta em ladrilhos esparsos (`Tile` $256 \times 256$) e composição restrita às regiões sujas.
2. **Pegada de Memória Esparsa**: `SparseGrid` aloca apenas tiles não vazios e executa poda (`PruneEmptyTiles`) ao final de traços, filtros, recortes e colagens.
3. **Estabilizador e dinâmica de tinta**: amortecimento temporal (`Stabilizer` níveis `0..15` e `S-1..S-7`), mistura de tinta (`BrushInkDynamics`), LUT de falloff e dither espacial anti-deadband (`brush_tile_stamper_math.hpp`).
4. **Motor C++20 Desacoplado da UI**: `core`, `brush`, `render`, `io`, `filters` e `cli` não incluem nenhum cabeçalho do Qt (gate G3 = 0 desde a fase F6), habilitando testes automatizados e execução headless sem servidor gráfico.

---

## 3. Camadas e Módulos (`Program/`)

```
+-----------------------------------------------------------------------------+
|                         ENTRADA & ORQUESTRAÇÃO                              |
|  • Program/main.cpp (QApplication, Logger, bootstrap headless/interativo)   |
|  • src/ui/main_window/startmain.{h,cpp} (Janela principal, abas e docks)    |
+------------------------------------+----------------------------------------+
                                     |
          +--------------------------+--------------------------+
          ▼                                                     ▼
+----------------------------------+       +----------------------------------+
|     UI & TEMAS (Qt 6 Widgets)    |       |     CLI HEADLESS (Qt-free)       |
| • canvas_widget (+ handlers)     |       | • cli/app_cli_runner.{hpp,cpp}   |
| • layer_panel (+ action/reorder) |       +----------------------------------+
| • tool_panel (+ sections/sync)   |
| • document_controller / menus    |
| • ui/theme/ (presets, fields,    |
|   project/, codec & .theme I/O)  |
+-----------------+----------------+
                  | Comandos & DocumentTransaction
                  ▼
+-----------------------------------------------------------------------------+
|                          MOTOR C++20 & FERRAMENTAS                          |
+--------------+--------------+--------------+--------------+-----------------+
|    BRUSH     |     CORE     |    RENDER    |      IO      | TOOLS & FILTERS |
| • Stabilizer | • Canvas     | • Renderer   | • DrawIO     | • Bucket/Grad.  |
| • Interpol.  | • Layer/Id() | • BlendRow   | • Sai2 R/W   | • Crop/Move     |
| • Engine     | • SparseGrid | • Cache LRU  | • DPCM Codec | • SelectionTool |
| • Stamper    | • HistoryMgr | • PixelConv. | • TileDecode | • TransformTool |
| • InkDynamics| • DocTrans.  | • WorkerPool | • AtomicFile | • FilterRunner  |
| • StrokeSess.| • CanvasOps  | • BenchRun.  | • BrushStore | • FilterMath    |
+--------------+--------------+--------------+--------------+-----------------+
```

### Resumo por Diretório (`Program/src/`)

| Módulo | Responsabilidade Principal | Arquivos de Destaque |
|---|---|---|
| `core/` | Documento, identidade por `Layer::Id()`, `Tile` $256 \times 256$, `SparseGrid`, histórico transacional (Undo/Redo por delta de ladrilhos) e `Selection` | `canvas.{hpp,cpp}`, `canvas_grid_ops.{hpp,cpp}`, `history_operations.{hpp,cpp}`, `document_transaction.{hpp,cpp}`, `layer.hpp` |
| `brush/` | Amortecimento (`Stabilizer`), interpolação de distância, carregador de ponta (`BrushTip`), presets embutidos, dinâmica de tinta e rasterização de dabs por canal | `brush_engine.{hpp,cpp}`, `brush_default_presets.{hpp,cpp}`, `brush_ink_dynamics.{hpp,cpp}`, `brush_tile_stamper*.cpp`, `stroke_session.{hpp,cpp}` |
| `render/` | Pipeline multi-worker determinístico por ladrilho, modos de mesclagem SIMD, `TileProjectionCache` LRU e `BenchRunner` headless | `renderer.{hpp,cpp}`, `blend_row.hpp` e `blend_row_*.{hpp,cpp}` (SSE2), `tile_pixel_convert.{hpp,cpp}`, `tile_projection_cache.{hpp,cpp}`, `tile_compositor_pool.{hpp,cpp}` |
| `io/` | Persistência atômica `.draw` e `.sai2` (DPCM 14-bit + Exp-Golomb), leitor legado `.sai` v1, exportação e estados binários | `draw_io.{hpp,cpp}`, `sai2_writer.{hpp,cpp}`, `sai2_reader.{hpp,cpp}`, `sai2_dpcm_codec.{hpp,cpp}`, `sai2_tile_decoder.{hpp,cpp}`, `atomic_file.{hpp,cpp}` |
| `tools/` | Balde (`Bucket`), gradiente (`Gradient`), recorte (`Crop`), movimentação (`Move`), seleções e transformação afim/distorção (`TransformTool`) | `bucket_tool.cpp`, `gradient_tool.cpp`, `selection_tool.cpp`, `transform_capture.{hpp,cpp}`, `transform_geometry.{hpp,cpp}`, `transform_tool.cpp` |
| `filters/` | Processamento assíncrono em tiles com recorte de seleção e kernels de Brilho/Contraste, Matiz/Saturação e Desfoque Gaussiano separável | `filter_math.{hpp,cpp}`, `filter_runner.{hpp,cpp}` |
| `cli/` | Parser de CLI e executores headless (`--bench`, `--profile`, `--replay`) isolados de `QWidget`/`QApplication` | `app_cli_runner.{hpp,cpp}` |
| `net/` | Draw Coop, a pintura colaborativa em rede local ou VPN: protocolo binário versionado, Host autoritativo, réplica nos participantes e retomada de sessão depois de queda de conexão. Depende do motor e de `Qt6::Network`, sem widgets | `coop_protocol.{hpp,cpp}`, `coop_host.{hpp,cpp}`, `coop_client.{hpp,cpp}`, `coop_authority.{hpp,cpp}`, `coop_reliable.{hpp,cpp}` |
| `ui/` & `ui/theme/` | `CanvasWidget` e seus handlers (`Pointer`, `Key`, `ToolDispatcher`, `Stroke`, `Selection`, `Navigation`, `Render`), painel de camadas, menus, atalhos e QSS modular persistido em `.theme` | `canvas_widget*.{hpp,cpp}`, `canvas_tool_dispatcher.{hpp,cpp}`, `layer_reorder_handler.{hpp,cpp}`, `layer_row_menu.{hpp,cpp}`, `ui/theme/` |

---

## 4. Invariantes Arquiteturais

1. **Separação UI / Motor**: módulos do motor (`core`, `brush/engine`, `render`, `io`, `filters`, `cli`) não incluem headers de apresentação UI (`QWidget`, `QMainWindow`, `QDialog`). As pontes para o Qt ficam todas em `ui/qt_bridge/` (`qt_logger_bridge`, `brush_tip_qt_adapter`, `qt_raster_codec`, `renderer_qt_adapter.hpp`).
2. **Identidade Estável de Camadas**: camadas são referenciadas por `Layer::Id()` no histórico, cache de projeção, pastas pai e gravação — nunca por índice posicional volátil.
3. **Sem `GetTile`/`GetPixel` em Laços Críticos**: `Renderer::ResolveTileLayers` resolve todos os ponteiros (`pixels`, `mask_pixels`, `clip_pixels`) uma vez por ladrilho antes do loop por linha/pixel.
4. **Determinismo de Composição**: cada worker do `Renderer` utiliza `WorkerScratch` e `TileProjectionCache` isolados, garantindo saída idêntica bit a bit entre $1$ e $N$ threads.
5. **Modularidade e Legibilidade Estrita**: código sem compactação artificial (zero `if`/`for`/`while` de uma linha com instrução inline), funções coesas, nomes semânticos para constantes de domínio e arquivos `.cpp` mantidos abaixo de `400` linhas.
6. **Teardown Seguro de Persistência**: `StartMain::~StartMain()` invoca `WindowLayoutBuilder::DisconnectLayoutPersistence(*this)` antes da destruição dos widgets filhos, evitando disparo tardio de sinais de `QDockWidget` contra `WorkspaceLayoutStore`.
