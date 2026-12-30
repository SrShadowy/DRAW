# Catálogo Modular, Padrões de Código e Suíte de Testes

Um guia curto para se achar em `Program/` e nos **87 testes automatizados** (CTest).

---

## 1. Onde fica cada coisa

O mapa das pastas está no [`README.pt-BR.md`](../README.pt-BR.md) e o papel de cada módulo em
[`ARCHITECTURE.md`](ARCHITECTURE.md). Alguns pontos que ajudam a se achar:

- **Entrada:** `Program/main.cpp` abre a interface; `cli/app_cli_runner` cuida dos modos sem tela
  (`--record`, `--replay`, `--bench`, `--profile`, `--out`, `--repeat`), sem Qt.
- **Canvas (`ui/canvas/`):** um *handler* por assunto (ponteiro, teclado, ferramentas, traço,
  navegação, seleção, desenho na tela).
- **Pontes com o Qt:** todas em `ui/qt_bridge/`.
- **Regras de organização:** no máximo 400 linhas por arquivo e nada de código compactado (ver
  [`CONTRIBUTING.md`](../CONTRIBUTING.md)).

---

## 2. Testes Automatizados (87 entradas no CTest)

Cada teste é uma entrada do CTest e roda no próprio processo. Para não ligar um executável por teste, a maioria vive em três executáveis de grupo; sete têm executável próprio porque compilam fontes de `src/` diretamente. A fonte de verdade são os cadastros em `Program/tests/` (`suite_engine.cmake`, `suite_net.cmake`, `suite_ui.cmake` e `own_executables.cmake`, incluídos por [`Program/tests/CMakeLists.txt`](../Program/tests/CMakeLists.txt)); a lista abaixo é a de 2026-12-10 (`ctest -N` mostra a atual).

| Grupo | Testes | O que cobre |
|---|---|---|
| `test_suite_engine` | 23, mais o conjunto `BrushEditorEngine` | Motor sem interface: documento e histórico, filtros, camadas vetoriais (*Linework*), dedo e mistura de cor, mesclagem por linha, leitores de pincel (`.abr`, `.gbr`, zip), variações do carimbo, forma automática |
| `test_suite_ui` | 39 | Janela e widgets: canvas, camadas, pincéis no pipeline completo, temas, atalhos, perfis de layout, modo imersivo, canvas flutuante, balde, repintura do traço, editor de pincel e o Draw Coop com duas janelas |
| `test_suite_net` | 17 | Draw Coop sem interface: protocolo, sessão, réplica, camadas e Linework em rede, endurecimento contra entrada inválida e retomada depois de queda |
| Executável próprio | 7 | `MoveTool`, `SelectionCombine`, `GoldenReplay`, `MemoryPruning`, `ShortcutRegistry`, `AbrImport`, `KritaBrushImport` |

**`test_suite_engine`**: `EngineHeadless`, `ViewState`, `CanvasRecoveryHistory`, `Filters`, `WandCropUndo`, `LineworkModel`, `LineworkIO`, `LineworkIORobustness`, `LineworkEditing`, `LineworkHistory`, `LineworkCut`, `SmudgeDirection`, `SmudgeMix`, `CanvasSnapshot`, `BlendRowNormal`, `BlendRowModes`, `DrawIOBuffer`, `AbrReader`, `GbrReader`, `ZipReader`, `DabVariation`, `SketchMode`, `BrushTexture`, `AutoShape`, e `BrushEditorEngine` (que reúne `Ribbon`, `TextureProcedural`, `TipProcedural`, `ColorJitter` e `Sensors`).

**`test_suite_ui`**: `LineworkUi`, `LayerColor`, `TileComposite`, `LayerClipboard`, `LayerThumbnail`, `PerfMonitor`, `AboutDialog`, `LayerSelection`, `StatePersistence`, `BusyOverlay`, `Theme`, `IOFormats`, `ToolsSuite`, `BrushPipeline`, `CompositorLayers`, `ToolPanelWheel`, `FloatingCanvas`, `UiInteractions`, `StrokeRepaint`, `CursorRingRegion`, `ViewGrayscale`, `ReferenceImage`, `ColorPalette`, `AutosaveAsync`, `ImmersiveMode`, `UserSettings`, `WorkspaceProfiles`, `WorkspaceProfilesUi`, `ShortcutsUi`, `ThemeEditor`, `CoopUi`, `CoopEditUi`, `CoopE2EUi`, `CoopResumeUi`, `BucketOptions`, `BucketReference`, `BucketGestures`, `AutoShapeUi`, `BrushEditor`.

**`test_suite_net`**: `CoopReplicaRebase`, `CoopLayerTree`, `CoopP1Latency`, `CoopBroadcast`, `CoopRedo`, `CoopP2Gaps`, `CoopLinework`, `CoopLineworkSession`, `CoopLayerSession`, `NetProtocol`, `CoopSession`, `NetEditProtocol`, `CoopDocument`, `CoopEditSession`, `CoopHardening`, `CoopResume`, `BrushParamCatalog`.

Pontos que valem para todos:

- **Imagens de referência**: `GoldenReplay` reproduz traços gravados e compara pixel a pixel com as imagens de `Program/tests/golden/`. Elas só são regeneradas com auditoria (causa e medição registradas).
- **Sem tela**: os testes de interface rodam com `QT_QPA_PLATFORM=offscreen`.
- **Arquivos temporários**: alguns testes gravam em `/tmp/DRAW`; se a pasta não existir, crie com `mkdir -p /tmp/DRAW`.

---

## 3. Comandos de Compilação, Testes e Benchmark

```bash
# 1. Configurar e compilar aplicativo e suíte de testes
cmake -B build/Desktop_Debug -G Ninja -S . -DDRAW_BUILD_TESTS=ON
ninja -C build/Desktop_Debug

# 2. Executar todos os testes sem abrir janela
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug --output-on-failure

# 2b. Um teste só, pelo CTest ou direto no executável do grupo
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug -R BlendRowModes
./build/Desktop_Debug/test_suite_engine BlendRowModes

# 3. Verificar desempenho base do motor (cenário small)
QT_QPA_PLATFORM=offscreen ./build/Desktop_Debug/DRAW --bench small
```
