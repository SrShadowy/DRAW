# AGENTS.md — DRAW

Porta de entrada para agentes neste repositório. Quatro camadas:

| Camada | Arquivo | Responde |
|---|---|---|
| **Engenharia** (como trabalhar) | [`.agentes/AGENTS.md`](.agentes/AGENTS.md) + [`.agentes/regras/`](.agentes/regras/) | menor diff, baseline, classes 1–4, verificação em camadas |
| **Arquitetura** (o que é inviolável aqui) | [`.agentes/AGENTS.md`](.agentes/AGENTS.md) §2–§4 + [`.agentes/agentes/`](.agentes/agentes/) | invariantes, transação, determinismo, compositor, fronteiras |
| **Execução** (o que fazer agora) | [`.agentes/ROADMAP.md`](.agentes/ROADMAP.md) | lista do que falta (explicação, decisões e gates em [`.agentes/ROADMAP_DETALHES.md`](.agentes/ROADMAP_DETALHES.md)); as concluídas (F0–F20) em [`.agentes/done.md`](.agentes/done.md) |
| **Funcional** (como o DRAW se comporta) | [`agents/`](agents/README.md) | fichas de comportamento por área |

Conflito: funcional define *o quê*, arquitetura define *como*, roadmap define *quando*.

---

## Ficha rápida

- **O que é**: estúdio de pintura digital C++20 + Qt 6, de traço leve e determinístico. Programa próprio: binários proprietários não são referência (ver [`docs/CLEANROOM_POLICY.md`](docs/CLEANROOM_POLICY.md)); `.sai`/`.sai2` são só formatos de arquivo que ele abre.
- **Build**: `cmake -B build/Desktop_Debug -G Ninja -S . && ninja -C build/Desktop_Debug`
- **Rodar**: `./run.sh` · headless: `QT_QPA_PLATFORM=offscreen ./build/Desktop_Debug/DRAW`
- **Testes**: CTest em `Program/tests/` — **85/85** (2026-12-28: são **85 entradas no CTest para 204 testes**, porque os testes pequenos dividem uma entrada por família, ver "Testes em grupos", `ProbesSmoke` cobre as sondas de medição num cenário mínimo, e dez testes que olham a tela rodam uma segunda vez com a vista pela placa de vídeo, nas entradas `<Nome>.Gpu` (`DRAW_GPU_VIEW=1`; cadastro com `draw_suite_gpu_variant` no fim de `suite_ui.cmake`; rodar só elas: `ctest -R '\.Gpu$'`); a tradução da interface acrescentou `UiTranslation` ao conjunto `DialogsUi` (guia em `Program/resources/i18n/README.md`: texto novo de interface leva `tr` e passa por `scripts/update_translations.sh`); copiar e encerrar, `ClipboardExit` (confere o código de saída); um `draw.log` por abertura, `LogRotation`; o aviso de que a sessão anterior caiu, `SessionMarker`; o sistema encerrando a sessão com desenho aberto, `SessionEnd`; a falta de memória no meio do traço, `LowMemoryStroke` e `MemoryReserve` (ao conjunto `CanvasEngine`); o rascunho por thread, `ThreadScratch` ao mesmo conjunto; a F54 acrescentou `ShapeUi` (ferramenta Formas); a lupa do conta-gotas, `EyedropperLoupeUi` ao conjunto `DialogsUi`; a lista de camadas que não sai do lugar, `LayerListScroll` ao conjunto `LayersUi`; soltar uma camada entre duas pastas, `LayerDrop` ao mesmo conjunto; a máscara de pasta, `FolderMask` ao conjunto `LayersEngine`; o conta-gotas único, `ReferenceEyedropperUi` ao conjunto `DialogsUi`; a F55, `GradientUi` (editor de degradê) e `Gradient` ao conjunto `ToolsUi`; a vista do canvas pela placa de vídeo (F64a, BETA) acrescentou `GpuView` ao conjunto `HeadlessUi`; a vista espelhada ou em ângulo reto, desenhada em pé e virada por cópia exata, `RightAngleView` ao mesmo conjunto; o carimbo do Óleo Real pela placa (F64d, BETA) acrescentou `GpuDab`, que compara com o processador por tolerância; o estado da placa (quem desenha cada frente e por quê, `docs/GPU.md` P1) acrescentou `GpuStatus`; a negociação de capacidades do carimbo (`docs/GPU.md` P2) acrescentou `DabCapabilities` ao conjunto `BrushStrokeEngine`; o seletor de placa de vídeo (Preferências → Desempenho, `docs/GPU.md` §3.3) acrescentou `GpuDevices`; a camada residente na placa (`docs/GPU.md` §3.2) acrescentou `LayerSandwich` ao conjunto `LayersEngine` e `GpuResidentUi` (a tela durante o traço, por tolerância); o canvas como superfície da placa (F64b) acrescentou `GpuSurface`; soltar um traço gigante sem parar a janela acrescentou `GpuStrokeLanding`; os favoritos da barra da esquerda (F34c) acrescentaram `BrushFavorites` ao conjunto `BrushUi`; a F34e acrescentou à mesma entrada as cinco provas da ordem única (fixas e atalhos juntos), a F34f mais duas (menu do atalho e atalho de teclado do pincel), e o ícone importado da F34b entrou no `test_brush_organization`; a tela que acompanha o traço pesado acrescentou `HeavyStrokePresent`, a fila de eventos da caneta, `StrokeQueueUi`, e a prova de conceito da pincelada em segundo plano, `StrokeWorkerUi`; a gravação em segundo plano do layout e das preferências acrescentou `BackgroundSave` ao conjunto `FileReaders`; a leitura fora da folha do óleo gigante acrescentou `GiantSmudgeGolden` ao conjunto `BrushStrokeEngine`; as cores recentes acrescentaram `RecentColorsUi`; o painel de histórico, `HistoryPanelUi`; a simetria na sala (F41f), o commit de traço só com a diferença, as duas pistas de envio e a limpeza da fila acrescentaram `CoopSymmetry`, `CoopCommitDiff`, `CoopConnectionLanes` e `CoopQueue` ao conjunto `CoopLoopback`; a proteção do convidado contra anfitrião abusado acrescentou `CoopGuestGuard` ao mesmo conjunto; a senha provada pelos dois lados e a conexão cifrada (protocolo 15), `CoopSecure`; expulsar e banir da sala, `CoopRemovePeer` ao conjunto `CoopLoopback`; os limites do Linework na sala, `CoopLineworkLimits`; as salas online (F66) acrescentaram `CoopTransport` ao conjunto `CoopModel`, `CoopOnlineRoom` ao conjunto `CoopLoopback` e `CoopRoomsUi`; as telas novas do coop acrescentaram `CoopServers` ao conjunto `CoopPanelsUi` (servidores guardados: arquivo e janela; `DRAW_TEST_SHOTS=<pasta>` grava as imagens das telas nele e no `CoopRoomsUi`); a barra de menus reorganizada acrescentou `MenusUi` (ordem e letras de acesso sem repetição, nas duas línguas; menus e Preferências cabendo em tela pequena); o desfazer da sala por participante acrescentou `CoopUndoQuota` ao conjunto `CoopModel`; o quadro do Ctrl+T com tamanho fixo na tela acrescentou `TransformFrameZoom` ao conjunto `ToolsUi`; a borda do Ctrl+T acrescentou `TransformEdge` ao conjunto `ToolsUi`; a F22 acrescentou `Liquify` ao conjunto `LayersEngine` (núcleo do liquify), `LiquifyUi` (a ferramenta na janela real, em uma camada, em pasta, em camadas marcadas e com os ganchos da sala) e `CoopLiquify` ao conjunto `CoopLoopback` (liquify com anfitrião e convidado de verdade); o recorte pela pasta inteira acrescentou `ClipToFolder` ao conjunto `LayersEngine`; a pasta isolada acrescentou `IsolatedFolder` ao conjunto `LayersEngine` e `IsolatedFolderUi` ao conjunto `LayersUi`; a F42a/F42b acrescentou `ExportUi` ao conjunto `DialogsUi` (exportar sem o papel e camada por camada); a F63 acrescentou `BucketShape` ao conjunto `ToolsUi` (forma à mão preenchida); redimensionar na sala (F44d) acrescentou `CoopResize` ao conjunto `CoopLoopback`; o coop da F39d e da F52 acrescentou `CoopGroupGesture` e `CoopMergeSession` ao conjunto `CoopLoopback`; os painéis do pincel (F62) acrescentaram `ToolPanelDocksUi`; o contorno de pasta ao riscar acrescentou `GroupOutlineRepaint`; a F51 acrescentou `CanvasReorient` (ao conjunto `CanvasEngine`), `CanvasReorientUi` (girar e espelhar o documento) e, no clique direito, `CanvasContextMenu` e, no quadro do Ctrl+T, `TransformMirror` ao conjunto `ToolsUi`; o Dedo e o Desfoque sobre área vazia acrescentaram `EmptyAreaStamp` ao conjunto `BrushStrokeEngine`; a abertura de `.psd` e `.kra` acrescentou `PsdReader` e `KraReader`; os arquivos pequenos que pedem memória demais, `HostileFiles` ao conjunto `FileReaders`; o motivo da queda no log, `CrashLog` (o teste derruba a si mesmo num processo à parte); a gravação de `.psd`, `PsdWriter`; a F49 acrescentou `PressureCurveUi` (curva de pressão da caneta); a otimização do pincel gigante acrescentou `LargeDabGolden` (carimbo grande fixado por hash) e `ColorBlendPixel` (mistura por pixel em SSE2 igual à de referência) ao conjunto `BrushEditorEngine`; a caneta e a borracha de seleção acrescentaram `SelectionStroke` e `SelectionBrushUi`; a F52 acrescentou `LayerMerge` (mesclar visíveis e achatar imagem); a F50 acrescentou `RecentFilesUi` (Abrir recente); a F38/F39 acrescentaram `LayerTree` (grupos aninhados e alvos do gesto) e `GroupGesturesUi` (mover e Ctrl+T em grupo); a F47 acrescentou `BrushValueTyping` (digitar o valor nos sliders do pincel); a F43 acrescentou `ColorWheelShapes` (formatos do seletor de cor e sliders debaixo da roda); a cor transparente como borracha acrescentou `TransparentColor` ao conjunto `BrushEditorEngine`; a F25 acrescentou `LayerMask` e `LayerMaskUi` (máscara de camada) e `CoopMask` ao conjunto `CoopLoopback` (a máscara na sala); a F41e acrescentou `SymmetryUi` (simetria do traço: espelho e radial); a F41c/F41d acrescentou `GuideUi` (régua reta e guias de perspectiva); a F36c acrescentou `BrushDragUi` (Ctrl+Alt + arrastar ajusta o pincel); a F48 acrescentou `PenButtonsUi` (modificadoras e botões da caneta); a F45 acrescentou `InputFilter` (toque e cópia da caneta não pintam); a F40 acrescentou `test_brush_organization` (tópicos e tags); a memória de seleção por categoria acrescentou `test_tool_selection_memory`; a F44 acrescentou `test_canvas_resize`; a F37 acrescentou `test_update_check`; a F21h acrescentou `test_wet_paint`; a F21i acrescentou `BrushStore` e `BrushPack` ao conjunto `BrushEditorEngine`; a F21g acrescentou `test_bristles`; o anel do cursor em faixas acrescentou `test_cursor_ring_region`; os modos de mesclagem em SSE2 acrescentaram `test_blend_row_modes`; a F35 acrescentou `test_coop_resume` e `test_coop_resume_ui`; a repintura do traço acrescentou `test_stroke_repaint`; a mesclagem Normal em SSE2, `test_blend_row_normal`; editor de pincel acrescentou `test_brush_editor` e o conjunto `BrushEditorEngine` com `test_ribbon`, `test_texture_procedural`, `test_tip_procedural`, `test_color_jitter` e `test_sensors`; F26 acrescentou `test_auto_shape` e `test_auto_shape_ui`; F21a, `test_brush_param_catalog`; F28/F29/F30 acrescentaram
  `test_view_grayscale`, `test_reference_image` e `test_color_palette`; F23e acrescentou `test_bucket_gestures`; F23c, `test_bucket_reference`; F23a/F23b, `test_bucket_options`; F21 acrescentou `test_smudge_mix`; F12 acrescentou
  `test_shortcut_registry` e `test_shortcuts_ui`; F16, `test_theme_editor`; importar pincéis, `test_abr_reader`, `test_abr_import`, `test_gbr_reader`, `test_krita_brush_import`, `test_zip_reader`; F17, `test_dab_variation`; F18, `test_sketch_mode`; F19, `test_brush_texture`). A F53 acrescentou
  `BorderStroke` e `GroupBorder` ao conjunto `BrushStrokeEngine`/`LayersEngine` e `CoopBorder` ao
  conjunto `CoopModel` (contorno do pincel e da pasta). Alguns testes gravam em `/tmp/DRAW`, que o despachante dos grupos cria. Goldens de pincel só
  se regeneram com auditoria (causa + medição no ROADMAP, ver F13/E4 em `.agentes/done.md`). Rodar:
  `QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug`.
  **Na máquina do usuário, rodar leve** (pedido de 2026-12-09: `-j` alto trava o PC): build com
  `nice -n 19 ninja -j4 -C ...` e testes com `nice -n 19 ctest -j2 ...`; benchmark pesado só um por vez.
  (F2 entregou replay determinístico; F8 acrescentou as suítes de Linework; F9a/F9b/F9c acrescentaram
  `test_user_settings`, `test_workspace_profiles` e `test_workspace_profiles_ui`.)
- **Testes em grupos** (2026-12-09; conjuntos por família em 2026-12-14): quase todos os testes
  vivem em 3 executáveis (`test_suite_ui`, `test_suite_net`, `test_suite_engine`). Rodar um só:
  `./build/Desktop_Debug/test_suite_ui Nome` (vale para qualquer teste, esteja ou não num conjunto).
  `main` sempre `int main(int argc, char** argv)` (o CMake renomeia). Funções em cabeçalho de
  teste: `inline` ou namespace anônimo (os testes do grupo dividem o executável). Cadastro: um
  arquivo por executável em `Program/tests/` (`suite_engine.cmake`, `suite_net.cmake`,
  `suite_ui.cmake`; os que compilam `src/` direto em `own_executables.cmake`), agrupado por
  conjunto; as funções estão em `cmake/DrawTestSuites.cmake`.
  - **Teste pequeno** (centésimos de segundo): `draw_suite_member(<grupo> <Conjunto> <Nome> arquivo.cpp)`.
    Os testes de um conjunto dividem UMA entrada do CTest e rodam em sequência no mesmo processo
    (abrir um processo por teste custa mais que o teste; no Wine são ~5 s cada). Conjuntos de hoje:
    `CanvasEngine`, `LayersEngine`, `LineworkEngine`, `BrushStrokeEngine`, `BrushEditorEngine`,
    `BlendRows`, `FileReaders` (motor); `CoopModel`, `CoopLoopback` (rede); `HeadlessUi`,
    `LayersUi`, `ToolsUi`, `BrushUi`, `ColorUi`, `SettingsUi`, `DialogsUi`, `CoopPanelsUi`
    (interface). Rodar um conjunto: `ctest -R '^ToolsUi$'`; a saída diz qual teste estava rodando.
  - **Teste que monta a janela inteira, mede tempo ou depende de começar com o processo limpo**:
    `draw_suite_test(<grupo> <Nome> arquivo.cpp)`, entrada própria e processo próprio.
  - **Fontes de `src/` compiladas direto** (sem a biblioteca, para provar que não dependem dela):
    `test_suite_tools` (mover e seleção, sem Qt) e `test_suite_brush_import` (importação de
    pincéis, só Qt Gui) são mini-grupos com as fontes listadas; `draw_add_test` fica para quem
    precisa de executável só seu (`GoldenReplay`, `MemoryPruning`, `ShortcutRegistry`).
  - **Comparar documentos muitas vezes**: `tests/canvas_pixel_hash.hpp` (ladrilho a ladrilho), não
    um laço de `GetPixel`.
  - **Esperar pela condição** (`WaitUntil`), não por tempo fixo.
- **Windows/Wine**: `Program/scripts/build_windows_cross.sh --tests` compila para Windows no Linux e
  roda a suíte no Wine (cada teste com teto de 300 s; ~5 min ao todo). O Wine ignora `QT_*` do Linux: use `WINEQT_QPA_PLATFORM=offscreen`
  (`GpuSurface` e `GpuResidentUi` só valem com `windows`). Rodar depois de mexer em
  caminhos de arquivo, threads, fontes/ícones ou estilo: é onde essas diferenças aparecem. No
  Windows `HOME`/`XDG` não isolam a pasta de dados: o despachante dos grupos apaga
  `%APPDATA%\<executável de teste>` antes de cada teste, então um teste não herda o que o outro
  deixou.
- **Alvos CMake**: `draw_engine` (motor, sem Qt) → `draw_net` → `draw_ui` (janela, widgets, temas,
  ferramentas, `resources/`) → `DRAW` (só `main.cpp` + CLI). `Program/CMakeLists.txt` é só o mapa
  (alvos e ligações); **fonte nova entra no `CMakeLists.txt` da própria pasta** de `src/` (`core/`,
  `brush/`, `render/`, `io/`, `filters/`, `net/`, `tools/`, `ui/`). Flags, dependências e Windows
  ficam em `cmake/` na raiz; a versão, só no `project()` da raiz. Teste com Qt Widgets liga `draw_ui`
  em vez de listar fontes de `src/ui`. `src/core` é dividida por assunto (`base/` tipos e log, `tiles/`, `canvas/`, `layers/`, `effects/` mesclagem, contorno e tinta molhada, `selection/`, `linework/`, `history/` histórico e transação). `src/ui` é dividida por assunto (`canvas/`, `brush/`, `layers/`,
  `tool_panels/`, `color/`, `coop/`, `dialogs/`, `preferences/`, `shortcuts/`, `workspace/`, `document/`,
  `qt_bridge/`, `common/`, `main_window/`, `theme/`); os formulários `.ui` ficam em `src/ui/forms/`.
- **Fonte de verdade**: `Program/`. O `src/` da raiz foi removido (commit `4989dc2`) — não ressuscitar.

## As regras essenciais

1. `Program/src` é o código real. O `src/` da raiz foi removido — não ressuscitar.
2. Identidade de camada é `Layer::Id()`, nunca índice.
3. Engine não inclui Qt: `core/`, `brush/`, `render/`, `io/` sem `<Q*>` (gate G3 = 0 desde F6).
4. Nenhum `GetTile`/`GetPixel` dentro de loop de pixel.
5. Sem número antes/depois, não existe "mais rápido".
6. Refatorar sempre, condensar nunca: guardas curtas (`if (!sel.HasSelection()) return;`) podem ficar em 1 linha; proibido compactar funções médias/maiores ou condições longas (ver [`.agentes/regras/02-organizacao.md`](.agentes/regras/02-organizacao.md)). Fora do teto, vale o menor diff.
7. Número mágico proibido (número com semântica tem nome): declare constantes no cabeçalho do próprio domínio (`brush_params.hpp`, `tile.hpp`, `canvas.hpp`); `core/base/types.hpp` só para primitiva compartilhada entre camadas. O passivo não cresce.

Antes de editar: leia [`.agentes/regras/05-sem-regressao.md`](.agentes/regras/05-sem-regressao.md).
