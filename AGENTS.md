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
- **Testes**: CTest em `Program/tests/`. Rodar:
  `QT_QPA_PLATFORM=offscreen nice -n 19 ctest --test-dir build/Desktop_Debug -j2`; um só ou uma
  família com `-R '^Nome$'`; quantos são, `ctest --test-dir build/Desktop_Debug -N`.
  - **Na máquina do usuário, rodar leve** (`-j` alto trava o PC): build com
    `nice -n 19 ninja -j4 -C ...`, testes com `-j2`, benchmark pesado só um por vez.
  - **Golden de pincel** só se regenera com auditoria: causa e medição escritas (ver F13/E4 em
    [`.agentes/done.md`](.agentes/done.md)).
  - **Vista pela placa de vídeo**: os testes que olham a tela rodam de novo nas entradas
    `<Nome>.Gpu` (`DRAW_GPU_VIEW=1`; cadastro com `draw_suite_gpu_variant`, no fim de
    `suite_ui.cmake`; só elas: `ctest -R '\.Gpu$'`).
  - **Texto novo de interface** leva `tr` e passa por `Program/scripts/update_translations.sh`
    (guia em `Program/resources/i18n/README.md`; quem confere é o `UiTranslation`).
  - **Imagens das telas**: `DRAW_TEST_SHOTS=<pasta>` nos testes que as gravam (`CoopServers`,
    `CoopRoomsUi`, `MenusUi`, `CanvasContextMenu`).
  - **Teste novo** ganha uma linha de comentário no cadastro (`suite_*.cmake`) dizendo o que prova.
    Este arquivo não guarda a lista nem a contagem: o que cada entrega acrescentou está no
    `done.md`, em "O que cada entrega acrescentou aos testes".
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
  - Alguns testes gravam em `/tmp/DRAW`, que o despachante dos grupos cria.
- **Windows/Wine**: `Program/scripts/build_windows_cross.sh --tests` compila para Windows no Linux e
  roda a suíte no Wine (cada teste com teto de 300 s; ~6 min, fora a compilação). `--only-tests` roda só a suíte, sem
  refazer o pacote em `dist/`. São 3 testes ao mesmo tempo (`DRAW_TEST_JOBS`), nunca dois do mesmo executável, com um
  Wine parado aberto: sem ele cada teste espera ~5 s os serviços do Wine fecharem. O Wine ignora `QT_*` do Linux: use `WINEQT_QPA_PLATFORM=offscreen`
  (`GpuSurface` e `GpuResidentUi` só valem com `windows`). Rodar depois de mexer em
  caminhos de arquivo, threads, fontes/ícones ou estilo: é onde essas diferenças aparecem. No
  Windows `HOME`/`XDG` não isolam a pasta de dados: o despachante dos grupos apaga
  `%APPDATA%\<executável de teste>` antes de cada teste (no Linux, `~/.qttest/share/<executável de
  teste>`), então um teste não herda o que o outro deixou.
- **Alvos CMake**: `draw_engine` (motor, sem Qt) → `draw_net` → `draw_ui` (janela, widgets, temas,
  ferramentas, `resources/`) → `DRAW` (só `main.cpp` + CLI). `Program/CMakeLists.txt` é só o mapa
  (alvos e ligações); **fonte nova entra no `CMakeLists.txt` da própria pasta** de `src/` (`core/`,
  `brush/`, `render/`, `io/`, `filters/`, `net/`, `tools/`, `ui/`). Flags, dependências e Windows
  ficam em `cmake/` na raiz; a versão, só no `project()` da raiz. Teste com Qt Widgets liga `draw_ui`
  em vez de listar fontes de `src/ui`. `src/core` é dividida por assunto (`base/` tipos e log, `tiles/`, `canvas/`, `layers/`, `effects/` mesclagem, contorno e tinta molhada, `selection/`, `linework/`, `history/` histórico e transação). `src/ui` é dividida por assunto (`canvas/`, `brush/`, `layers/`,
  `tool_panels/`, `color/`, `coop/`, `dialogs/`, `references/`, `preferences/`, `shortcuts/`, `workspace/`, `document/`,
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
