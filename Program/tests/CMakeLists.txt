cmake_minimum_required(VERSION 3.16)

# Configuração comum de um executável de teste (includes, motor, Qt, asserts sempre ligados).
function(draw_setup_test_target TARGET_NAME QT_LIBS)
    target_include_directories(${TARGET_NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${CMAKE_CURRENT_BINARY_DIR}
    )
    target_link_libraries(${TARGET_NAME} PRIVATE draw_engine ${QT_LIBS})
    # Os ícones de ferramenta (SVG) vêm de src/ui, compilado em quase todo teste com Widgets.
    if ("${QT_LIBS}" MATCHES "Widgets")
        target_link_libraries(${TARGET_NAME} PRIVATE Qt6::Svg)
    endif()
    # Os testes verificam com assert(): em Release (NDEBUG) o assert some JUNTO com a chamada que
    # estiver dentro dele e o teste "passa" sem testar nada. Liga sempre, qualquer que seja o build.
    if (MSVC)
        target_compile_options(${TARGET_NAME} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${TARGET_NAME} PRIVATE -UNDEBUG)
    endif()
    if ("${QT_LIBS}" STREQUAL "")
        set_target_properties(${TARGET_NAME} PROPERTIES
            AUTOMOC OFF
            AUTOUIC OFF
            AUTORCC OFF
        )
    endif()
    draw_add_windows_manifest(${TARGET_NAME})
endfunction()

# Teste com executável próprio (só os que compilam fontes de src/ direto, sem a biblioteca).
function(draw_add_test TARGET_NAME CTEST_NAME QT_LIBS)
    add_executable(${TARGET_NAME} ${ARGN})
    draw_setup_test_target(${TARGET_NAME} "${QT_LIBS}")
    add_test(NAME ${CTEST_NAME} COMMAND ${TARGET_NAME})
endfunction()

# Grupos de teste: vários testes num executável só (liga uma vez, em vez de uma vez por teste). Cada
# teste continua uma entrada própria do CTest e roda no PRÓPRIO processo (`<grupo> <Nome>`), então o
# estado global, o QApplication e os arquivos temporários seguem isolados como antes. O `main` de
# cada arquivo vira `draw_test_<arquivo>` (definição só naquele arquivo); o despachante é gerado
# de suite_main.cpp.in. Grupos: test_suite_ui (draw_ui), test_suite_net (draw_net), test_suite_engine.
# Põe o arquivo no executável do grupo e no despachante (`<grupo> <Nome>`), sem entrada no CTest.
function(draw_suite_case SUITE NAME SOURCE)
    get_filename_component(stem ${SOURCE} NAME_WE)
    set_property(SOURCE ${SOURCE} APPEND PROPERTY COMPILE_DEFINITIONS "main=draw_test_${stem}")
    set_property(GLOBAL APPEND PROPERTY DRAW_SUITE_${SUITE}_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE})
    set_property(GLOBAL APPEND PROPERTY DRAW_SUITE_${SUITE}_CASES "${NAME}:draw_test_${stem}")
endfunction()

function(draw_suite_test SUITE CTEST_NAME SOURCE)
    draw_suite_case(${SUITE} ${CTEST_NAME} ${SOURCE})
    set_property(GLOBAL APPEND PROPERTY DRAW_SUITE_${SUITE}_CTEST ${CTEST_NAME})
endfunction()

# Teste pequeno (centésimos de segundo) dentro de um CONJUNTO: os testes do conjunto dividem UMA
# entrada do CTest, rodam em sequência no mesmo processo e param no primeiro que falhar (a saída
# diz qual estava rodando). Abrir um processo por teste custa mais que o teste: no Wine são ~5 s
# cada. Cada um continua rodando sozinho: `<grupo> <Nome>`. Só entra aqui teste que não depende
# de começar com o processo limpo; os que montam a janela inteira ou medem tempo ficam em
# draw_suite_test. O nome do conjunto não pode repetir o de um teste.
function(draw_suite_member SUITE GROUP NAME SOURCE)
    draw_suite_case(${SUITE} ${NAME} ${SOURCE})
    get_filename_component(stem ${SOURCE} NAME_WE)
    get_property(groups GLOBAL PROPERTY DRAW_SUITE_${SUITE}_GROUPS)
    if (NOT "${GROUP}" IN_LIST groups)
        set_property(GLOBAL APPEND PROPERTY DRAW_SUITE_${SUITE}_GROUPS ${GROUP})
        set_property(GLOBAL APPEND PROPERTY DRAW_SUITE_${SUITE}_CTEST ${GROUP})
    endif()
    set_property(GLOBAL APPEND PROPERTY DRAW_SUITE_${SUITE}_GROUP_${GROUP} "${NAME}:draw_test_${stem}")
endfunction()

# Um conjunto declarado de uma vez: draw_suite_group(<grupo> <Conjunto> <Nome> arquivo.cpp <Nome> arquivo.cpp ...)
function(draw_suite_group SUITE GROUP)
    set(pairs ${ARGN})
    while(pairs)
        list(POP_FRONT pairs name source)
        draw_suite_member(${SUITE} ${GROUP} ${name} ${source})
    endwhile()
endfunction()

function(draw_finalize_suite SUITE QT_LIBS)
    get_property(sources GLOBAL PROPERTY DRAW_SUITE_${SUITE}_SOURCES)
    get_property(cases GLOBAL PROPERTY DRAW_SUITE_${SUITE}_CASES)
    get_property(groups GLOBAL PROPERTY DRAW_SUITE_${SUITE}_GROUPS)
    get_property(ctest_names GLOBAL PROPERTY DRAW_SUITE_${SUITE}_CTEST)
    set(SUITE_DECLS "")
    set(SUITE_ROWS "")
    foreach(entry IN LISTS cases)
        string(REPLACE ":" ";" parts "${entry}")
        list(GET parts 0 name)
        list(GET parts 1 fn)
        string(APPEND SUITE_DECLS "int ${fn}(int, char**);\n")
        string(APPEND SUITE_ROWS "    {\"${name}\", &${fn}},\n")
    endforeach()
    foreach(group IN LISTS groups)
        get_property(members GLOBAL PROPERTY DRAW_SUITE_${SUITE}_GROUP_${group})
        set(member_rows "")
        foreach(entry IN LISTS members)
            string(REPLACE ":" ";" parts "${entry}")
            list(GET parts 0 name)
            list(GET parts 1 fn)
            string(APPEND member_rows "        {\"${name}\", &${fn}},\n")
        endforeach()
        string(APPEND SUITE_DECLS "int draw_group_${group}(int argc, char** argv) {\n"
                                  "    return RunGroup(\"${group}\", {\n${member_rows}    }, argc, argv);\n}\n")
        string(APPEND SUITE_ROWS "    {\"${group}\", &draw_group_${group}},\n")
    endforeach()
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/suite_main.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/${SUITE}_main.cpp @ONLY)
    add_executable(${SUITE} ${sources} ${CMAKE_CURRENT_BINARY_DIR}/${SUITE}_main.cpp)
    draw_setup_test_target(${SUITE} "${QT_LIBS}")
    target_link_libraries(${SUITE} PRIVATE ${ARGN})
    foreach(name IN LISTS ctest_names)
        add_test(NAME ${name} COMMAND ${SUITE} ${name})
        # Dois processos iniciando o MESMO executável ao mesmo tempo falham às vezes com "text file
        # is busy" (visto no disco exFAT do projeto). Testes do mesmo grupo não rodam juntos; os
        # grupos entre si, sim.
        set_tests_properties(${name} PROPERTIES RESOURCE_LOCK ${SUITE})
    endforeach()
endfunction()

draw_suite_member(test_suite_engine CanvasEngine EngineHeadless test_engine_headless.cpp)

draw_suite_member(test_suite_engine CanvasEngine ViewState test_view_state.cpp)

draw_suite_member(test_suite_engine CanvasEngine CanvasRecoveryHistory test_canvas_recovery_history.cpp)

# F44 — tamanho do canvas: crescer/diminuir com âncora, DPI, máscara, umidade, seleção, Linework
# e o snapshot de um passo de desfazer.
draw_suite_member(test_suite_engine CanvasEngine CanvasResize test_canvas_resize.cpp)
# F25 — máscara de camada: compositor, criar/excluir/aplicar, desfazer e .draw.
draw_suite_member(test_suite_engine LayersEngine LayerMask test_layer_mask.cpp)
# F38/F39a — grupos aninhados (visibilidade e opacidade pela cadeia) e alvos de mover/transformar.
draw_suite_member(test_suite_engine LayersEngine LayerTree test_layer_tree.cpp)
# F52 — Mesclar visíveis e Achatar imagem (mesma imagem do compositor, um passo de desfazer).
draw_suite_member(test_suite_engine LayersEngine LayerMerge test_layer_merge.cpp)
# Caneta e borracha de seleção: o traço de borda dura vira seleção (núcleo).
draw_suite_member(test_suite_engine BrushStrokeEngine SelectionStroke test_selection_stroke.cpp)
# Carimbo grande do modo Cor fixado por hash (miolo de ladrilhos inteiros e borda esfumada).
draw_suite_member(test_suite_engine BrushStrokeEngine LargeDabGolden test_large_dab_golden.cpp)

# Ferramentas sem Qt e sem a biblioteca de interface (mover e seleção): um executável só, que
# compila as fontes de tools/ direto, e uma entrada no CTest. Fechado mais abaixo, junto da lista
# de fontes da seleção.
draw_suite_member(test_suite_tools ToolsNoQt MoveTool test_move_tool.cpp)

draw_suite_member(test_suite_engine CanvasEngine Filters test_filters.cpp)

draw_suite_member(test_suite_engine CanvasEngine WandCropUndo test_wand_crop_undo.cpp)

draw_suite_member(test_suite_engine LineworkEngine LineworkModel test_linework_model.cpp)

draw_suite_member(test_suite_engine LineworkEngine LineworkIO test_linework_io.cpp)
set_property(SOURCE test_linework_io.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    DRAW_TEST_TMP_PREFIX="io"
)

draw_suite_member(test_suite_engine LineworkEngine LineworkIORobustness test_linework_io_robustness.cpp)
set_property(SOURCE test_linework_io_robustness.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_TMP_PREFIX="rob"
)

draw_suite_member(test_suite_engine LineworkEngine LineworkEditing test_linework_editing.cpp)

draw_suite_member(test_suite_ui ToolsUi LineworkUi test_linework_ui.cpp)
# F38/F39 — grupos no canvas real: olho do grupo de cima, mover e Ctrl+T no conteúdo do grupo.
draw_suite_member(test_suite_ui LayersUi GroupGesturesUi test_group_gestures_ui.cpp)
# Caneta e borracha de seleção no canvas real e no painel de ferramentas.
draw_suite_member(test_suite_ui ToolsUi SelectionBrushUi test_selection_brush_ui.cpp)

draw_suite_member(test_suite_engine LineworkEngine LineworkHistory test_linework_history.cpp)

# Ferramenta de seleção sem a biblioteca de interface. F23f: a varinha usa a detecção do balde
# (C++ puro, sem Qt), que vem junto.
set(SELECTION_TOOL_TEST_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/tools/selection_tool.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/tools/bucket_tool.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/tools/bucket_detect.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/tools/bucket_fill_mask.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/tools/bucket_fill_writer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/tools/bucket_source.cpp
)

draw_suite_member(test_suite_tools ToolsNoQt SelectionCombine test_selection_combine.cpp)
draw_finalize_suite(test_suite_tools "")
target_sources(test_suite_tools PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/tools/move_tool.cpp
    ${SELECTION_TOOL_TEST_SOURCES}
)

draw_add_test(test_golden_replay GoldenReplay Qt6::Gui
    golden/test_golden_replay.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/qt_bridge/qt_raster_codec.cpp
)
# Caminho ABSOLUTO dos goldens versionados. O relativo antigo ("Program/tests/golden") resolvia
# dentro de build/ e o teste gerava as proprias referencias (F13/E4, achado de 2026-12-05).
target_compile_definitions(test_golden_replay PRIVATE
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
)

draw_suite_member(test_suite_ui HeadlessUi LayerColor test_layer_color.cpp)

draw_suite_test(test_suite_ui TileComposite test_tile_composite.cpp)

draw_add_test(test_memory_pruning MemoryPruning Qt6::Gui
    test_memory_pruning.cpp
    ${SELECTION_TOOL_TEST_SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/qt_bridge/qt_raster_codec.cpp
)

draw_suite_member(test_suite_ui LayersUi LayerClipboard test_layer_clipboard.cpp)

draw_suite_member(test_suite_ui LayersUi LayerThumbnail test_layer_thumbnail.cpp)

draw_suite_test(test_suite_ui PerfMonitor test_perf_monitor.cpp)

draw_suite_member(test_suite_ui DialogsUi AboutDialog test_about_dialog.cpp)

draw_suite_member(test_suite_ui LayersUi LayerSelection test_layer_selection.cpp)

draw_suite_member(test_suite_ui SettingsUi StatePersistence test_state_persistence.cpp)

draw_suite_member(test_suite_ui DialogsUi BusyOverlay test_busy_overlay.cpp)

draw_suite_member(test_suite_ui DialogsUi Theme test_theme.cpp)

draw_suite_member(test_suite_ui DialogsUi IOFormats test_io_formats.cpp)

draw_suite_member(test_suite_ui ToolsUi ToolsSuite test_tools_suite.cpp)

draw_suite_member(test_suite_ui BrushUi BrushPipeline test_brush_pipeline.cpp)

draw_suite_member(test_suite_ui DialogsUi CompositorLayers test_compositor_layers.cpp)

# F11 — Canvas flutuante: atalhos e drop sobrevivem ao reparent; geometria persiste.
# F15 — rolar o painel com o cursor sobre um slider nao pode mexer no pincel (Caneta G "sem riscar").
draw_suite_member(test_suite_ui ToolsUi ToolPanelWheel test_tool_panel_wheel.cpp)
# F47 — digitar o valor nos sliders do pincel (tamanho em px e as linhas em %).
draw_suite_member(test_suite_ui BrushUi BrushValueTyping test_brush_value_typing.cpp)

# Atalhos B/P/E e botões da faixa voltam ao último item usado na categoria (pincel/preset).
draw_suite_member(test_suite_ui ToolsUi ToolSelectionMemory test_tool_selection_memory.cpp)

draw_suite_test(test_suite_ui FloatingCanvas test_floating_canvas.cpp)

draw_suite_test(test_suite_ui UiInteractions test_ui_interactions.cpp)

# Repintura da tela durante o traço: só a vizinhança do carimbo, igual à repintura completa.
# Vista girada: emendas entre ladrilhos sem pixel da cor do papel.
draw_suite_test(test_suite_ui StrokeRepaint test_stroke_repaint.cpp)

# Anel do cursor durante o traço: com pincel grande e pressão leve, repinta só as faixas do anel.
draw_suite_test(test_suite_ui CursorRingRegion test_cursor_ring_region.cpp)

# F28 — vista em preto e branco: so na apresentacao (I7), sem tocar no documento.
draw_suite_member(test_suite_ui ColorUi ViewGrayscale test_view_grayscale.cpp)

# F29 — janela de referencia (fora do documento).
draw_suite_member(test_suite_ui DialogsUi ReferenceImage test_reference_image.cpp)

# F30 — cores recentes e paleta extraida de imagem (settings.bin + amostras).
draw_suite_member(test_suite_ui ColorUi ColorPalette test_color_palette.cpp)

draw_suite_member(test_suite_engine BrushStrokeEngine SmudgeDirection test_smudge_direction.cpp)

draw_suite_test(test_suite_engine SmudgeMix test_smudge_mix.cpp)
draw_suite_member(test_suite_engine BrushStrokeEngine Bristles test_bristles.cpp)

draw_suite_member(test_suite_engine CanvasEngine CanvasSnapshot test_canvas_snapshot.cpp)

# Mesclagem Normal em SSE2: igual à conta de referência, bit a bit.
draw_suite_member(test_suite_engine BlendRows BlendRowNormal test_blend_row_normal.cpp)

# Demais modos em SSE2 e linha preparada (máscara, recorte, cor de camada): iguais à referência.
draw_suite_member(test_suite_engine BlendRows BlendRowModes test_blend_row_modes.cpp)

draw_suite_test(test_suite_ui AutosaveAsync test_autosave_async.cpp)

draw_suite_test(test_suite_ui ImmersiveMode test_immersive_mode.cpp)

# F9a — preferencias do usuario (settings.bin): round-trip, sanitizacao, corrupcao, migracao.
draw_suite_member(test_suite_ui SettingsUi UserSettings test_user_settings.cpp)

# F9b/F9c — perfis de layout (workspaces.bin): Default imutavel, fallback, saveState restaurado.
# Nivel puro: io/workspaces + Store Qt, sem montar a janela.
draw_suite_member(test_suite_ui SettingsUi WorkspaceProfiles test_workspace_profiles.cpp)
# Nivel UI: StartMain real (saveState byte a byte, TAB, dialogo de Preferencias).
draw_suite_test(test_suite_ui WorkspaceProfilesUi test_workspace_profiles_ui.cpp)

# F12 — atalhos personalizados. Nivel puro: tabela acao -> 3 combinacoes + apendice do settings.bin.
draw_add_test(test_shortcut_registry ShortcutRegistry Qt6::Gui
    test_shortcut_registry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/shortcuts/shortcut_actions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/shortcuts/shortcut_registry.cpp
)
# Nivel UI: StartMain real (teclado + menus seguem o registry) e a pagina Preferencias -> Atalhos.
draw_suite_test(test_suite_ui ShortcutsUi test_shortcuts_ui.cpp)

# F50 — "Abrir recente": lista no settings.bin e submenu do menu Arquivo.
draw_suite_member(test_suite_ui SettingsUi RecentFilesUi test_recent_files_ui.cpp)

# F43 — formatos do seletor de cor (triângulo, esfera cromática, quadrado) e sliders debaixo da roda.
draw_suite_member(test_suite_ui ColorUi ColorWheelShapes test_color_wheel_shapes.cpp)

# F16 — editor de tema (Preferencias -> Interface): pagina gerada do esquema, preview ao vivo.
draw_suite_test(test_suite_ui ThemeEditor test_theme_editor.cpp)

draw_suite_test(test_suite_engine DrawIOBuffer test_draw_io_buffer.cpp)
set_property(SOURCE test_draw_io_buffer.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    DRAW_TEST_TMP_PREFIX="buffer"
)

# F14/C0 — medidor de determinismo entre plataformas. NAO e teste do CTest: imprime hashes de pixel
# para comparar Linux x Windows (ver .agentes/ROADMAP.md, F14).
add_executable(coop_determinism_probe coop/coop_determinism_probe.cpp)
target_include_directories(coop_determinism_probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(coop_determinism_probe PRIVATE draw_engine)
set_target_properties(coop_determinism_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_definitions(coop_determinism_probe PRIVATE
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
)
if (OpenMP_CXX_FOUND)
    target_link_libraries(coop_determinism_probe PRIVATE OpenMP::OpenMP_CXX)
endif()

# F14 — previa do convidado nao muda ao soltar com commits atrasados (rebase na replica).
draw_suite_member(test_suite_net CoopModel CoopReplicaRebase test_coop_replica_rebase.cpp)

# F14/C3a — estrutura de camadas e pastas sem rede: arvore, diferenca, regras de dono (ficha 16 §6c).
draw_suite_member(test_suite_net CoopModel CoopLayerTree test_coop_layer_tree.cpp)

# F14 — backlog P1: TCP_NODELAY, FrameDecoder sem lixo, Ping estrito, lote de StrokePoints.
draw_suite_test(test_suite_net CoopP1Latency test_coop_p1_latency.cpp)

# F14 — broadcast: codifica o quadro uma vez em vez de uma vez por peer.
draw_suite_member(test_suite_net CoopLoopback CoopBroadcast test_coop_broadcast.cpp)

# F14/C4 — refazer cooperativo (espelha o UNDO_REQUEST).
draw_suite_member(test_suite_net CoopLoopback CoopRedo test_coop_redo.cpp)

# F14/P2 — lacunas de robustez: versao obrigatoria, Pong pre-auth, base_seq, redes virtuais.
draw_suite_test(test_suite_net CoopP2Gaps test_coop_p2_gaps.cpp)

# F14/C3b — codec de Linework no fio, delta do modelo e id alocado pelo Host.
draw_suite_member(test_suite_net CoopModel CoopLinework test_coop_linework.cpp)

# F14/C3b — Linework pela rede: Host + 2 convidados, ids alocados pelo Host, modelo + pixels.
draw_suite_member(test_suite_net CoopLoopback CoopLineworkSession test_coop_linework_session.cpp)

# F14/C3a — estrutura de camadas pela rede (loopback): Host + 2 convidados, pastas/mesclar/duplicar.
draw_suite_member(test_suite_net CoopLoopback CoopLayerSession test_coop_layer_session.cpp)

# F14 — sonda de sessao REAL entre maquinas (Linux x Windows na LAN/VPN). NAO e teste do CTest:
# o visitante compara a previa de cada traco ao soltar com o resultado oficial do anfitriao.
add_executable(coop_session_probe coop/coop_session_probe.cpp)
target_include_directories(coop_session_probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(coop_session_probe PRIVATE draw_net Qt6::Network)
set_target_properties(coop_session_probe PROPERTIES AUTOUIC OFF AUTORCC OFF)

# F14/C1 — Draw Coop: protocolo de fio (codificacao pura, sem rede).
draw_suite_member(test_suite_net CoopModel NetProtocol test_net_protocol.cpp)

# F14/C1 — Draw Coop: sessao real em loopback (Host + clientes, TCP em 127.0.0.1).
draw_suite_member(test_suite_net CoopLoopback CoopSession test_coop_session.cpp)

# F14/C1 — Draw Coop na interface: menu Conexao, aba da sala e cursores remotos.
draw_suite_member(test_suite_ui CoopPanelsUi CoopUi test_coop_ui.cpp)

# F14/C2 — Draw Coop: mensagens de edicao (tracos, commits, camadas, permissoes).
draw_suite_member(test_suite_net CoopModel NetEditProtocol test_net_edit_protocol.cpp)

# F14/C2 — documento do Draw Coop sem rede (Host autoritativo + replicas, todos os modos de sala).
draw_suite_member(test_suite_net CoopModel CoopDocument test_coop_document.cpp)

# F14/C2 — edicao do Draw Coop pela rede (loopback): convergencia, permissoes, entrada tardia.
draw_suite_member(test_suite_net CoopLoopback CoopEditSession test_coop_edit_session.cpp)

# F14/C2 — ganchos de edicao do Draw Coop na interface (CanvasWidget e painel de Camadas).
draw_suite_member(test_suite_ui CoopPanelsUi CoopEditUi test_coop_edit_ui.cpp)

# F14/C2 — ponta a ponta pela interface (duas janelas, menu Conexao, pintura com mouse).
draw_suite_test(test_suite_ui CoopE2EUi test_coop_e2e_ui.cpp)

# F35 — queda e retomada pela interface (pintar fora do ar; recarga do documento na mesma aba).
draw_suite_test(test_suite_ui CoopResumeUi test_coop_resume_ui.cpp)

# F14 — endurecimento da conexao do Draw Coop (backlog P0): presenca, flush, half-open, snapshot grande.
draw_suite_test(test_suite_net CoopHardening test_coop_hardening.cpp)

# F35 — retomar depois de queda de conexao: corte no meio de traco, de operacao de camada, do
# snapshot e com fila; duplicata, historico estourado, prazo vencido e teto da fila.
draw_suite_test(test_suite_net CoopResume test_coop_resume.cpp)

# Importar pincel .abr (SPEC-005). Nivel puro: leitor em io/, vetores sintetizados, toda truncagem.
draw_suite_member(test_suite_engine FileReaders AbrReader test_abr_reader.cpp)
# Ponte Qt da importação de pincéis (só Qt Gui, sem Widgets nem a biblioteca de interface): PNG das
# pontas + presets do .abr (a ponta recarregada do PNG é idêntica à máscara) e pontas/presets do
# GIMP/Krita (SPEC-006). Os dois testes dividem um executável (as fontes de src/ui/brush compilam
# uma vez só) e uma entrada no CTest.
draw_suite_group(test_suite_brush_import BrushImport
    AbrImport test_abr_import.cpp
    KritaBrushImport test_krita_brush_import.cpp)
draw_finalize_suite(test_suite_brush_import Qt6::Gui)
target_sources(test_suite_brush_import PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/brush/abr_brush_import.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/brush/brush_import.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/brush/brush_mask_png.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/brush/kpp_brush_import.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/brush/kpp_dynamics.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/brush/brush_texture_qt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/brush/bundle_brush_import.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui/qt_bridge/brush_tip_qt_adapter.cpp
)

# SPEC-006 — pontas do GIMP/Krita (.gbr/.gih) e presets do Krita (.kpp). Nivel puro.
draw_suite_member(test_suite_engine FileReaders GbrReader test_gbr_reader.cpp)

# SPEC-006 §6 — leitor zip minimo (stored/deflate, CRC, limites) para o .bundle do Krita.
draw_suite_member(test_suite_engine FileReaders ZipReader test_zip_reader.cpp)

# F24 — abertura de documentos .psd (Photoshop) e .kra (Krita).
draw_suite_member(test_suite_engine FileReaders PsdReader test_psd_reader.cpp)
draw_suite_member(test_suite_engine FileReaders PsdWriter test_psd_writer.cpp)
draw_suite_member(test_suite_engine FileReaders KraReader test_kra_reader.cpp)

# F17 — variacao de carimbo: sorteio reproduzivel (I8), espalhamento/spray/tamanho/opacidade/rotacao,
# ponta animada, desligado = traco identico, e o round-trip no draw_brushes.json.
draw_suite_member(test_suite_engine BrushStrokeEngine DabVariation test_dab_variation.cpp)

# F18 — modo Sketch: ligacoes entre passadas, ponta nao carimbada, raio, densidade reproduzivel, JSON.
draw_suite_member(test_suite_engine BrushStrokeEngine SketchMode test_sketch_mode.cpp)

# F19 — textura de padrao (presa ao canvas, multiplicar/subtrair, forca pela pressao) e airbrush
# pelo tempo do evento.
draw_suite_member(test_suite_engine BrushStrokeEngine BrushTexture test_brush_texture.cpp)

draw_suite_member(test_suite_ui ToolsUi BucketOptions test_bucket_options.cpp)

draw_suite_member(test_suite_ui HeadlessUi BucketReference test_bucket_reference.cpp)

draw_suite_member(test_suite_ui ToolsUi BucketGestures test_bucket_gestures.cpp)

# F21a — catálogo de parâmetros do pincel (integridade; JSON, coop e estado guardam o que ele diz).
draw_suite_member(test_suite_net CoopModel BrushParamCatalog test_brush_param_catalog.cpp)

# F26 — forma automática (motor): tempo parado e reconhecimento.
draw_suite_member(test_suite_engine BrushStrokeEngine AutoShape test_auto_shape.cpp)

# F26 — forma automática no CanvasWidget real (tempo dos eventos, histórico de dois passos).
draw_suite_test(test_suite_ui AutoShapeUi test_auto_shape_ui.cpp)
# F45: toque e cópia da caneta (Windows Ink) não pintam.
draw_suite_member(test_suite_ui ToolsUi InputFilter test_input_filter.cpp)
draw_suite_test(test_suite_ui PenButtonsUi test_pen_buttons_ui.cpp)
# F36c: Ctrl+Alt + arrastar muda tamanho e densidade do pincel.
draw_suite_test(test_suite_ui BrushDragUi test_brush_drag_ui.cpp)
draw_suite_test(test_suite_ui PressureCurveUi test_pressure_curve_ui.cpp)
# F41c/F41d: régua reta e guias de perspectiva (modelo, ferramenta Régua e traço encaixado).
draw_suite_test(test_suite_ui GuideUi test_guide_ui.cpp)
# F41e: simetria do traço (espelho, quatro cantos, radial) contra os traços feitos um a um.
draw_suite_test(test_suite_ui SymmetryUi test_symmetry_ui.cpp)
# F25: máscara de camada na janela real (pintar nela, mover, simetria, aplicar).
draw_suite_test(test_suite_ui LayerMaskUi test_layer_mask_ui.cpp)

# F21b/F21c/F21d — editor de pincel (parâmetros do catálogo, teste fiel, ponta e textura desenhadas).
draw_suite_test(test_suite_ui BrushEditor test_brush_editor.cpp)

# F40 — pincéis organizados por sub-ferramenta (tópico) e tags: JSON, busca/filtro e editor.
draw_suite_member(test_suite_ui BrushUi BrushOrganization test_brush_organization.cpp)

# Editor de pincel, motor dos blocos (cada um leva centésimos de segundo; uma entrada só no CTest):
#   Ribbon — bloco 7, fita (imagem dobrada ao longo do traço);
#   TextureProcedural — bloco 2, textura: deslocamento, por carimbo, procedurais, receita no JSON;
#   TipProcedural — bloco 3, ponta procedural (forma, pontas, densidade, quadros, receita no JSON);
#   ColorJitter — bloco 4, variação de cor por carimbo ou por traço;
#   Sensors — bloco 5, sensores com curva (entradas, alvos, JSON);
#   BrushFile — F21c, um pincel num .drawbrush;
#   ColorBlendPixel — a mistura por pixel em SSE2 dá os mesmos bytes da conta de referência.
#   BrushStore — F21i, um .drawbrush por pincel, ordem da paleta e migração do JSON antigo.
#   BrushPack — F21i, pacote .drawbrushes (vários pincéis num fluxo zlib).
draw_suite_group(test_suite_engine BrushEditorEngine
    Ribbon test_ribbon.cpp
    TextureProcedural test_texture_procedural.cpp
    TipProcedural test_tip_procedural.cpp
    ColorJitter test_color_jitter.cpp
    TransparentColor test_transparent_color.cpp
    ColorBlendPixel test_color_blend_pixel.cpp
    Sensors test_sensors.cpp
    BrushFile test_brush_file.cpp
    BrushStore test_brush_store.cpp
    BrushPack test_brush_pack.cpp)

# F21h: tinta molhada entre traços (plano de umidade, pega, desfazer, mover). Fica no grupo de
# interface porque o mover (tools/move_tool) está no draw_ui.
draw_suite_member(test_suite_ui HeadlessUi WetPaint test_wet_paint.cpp)

# F37 — aviso de atualização: comparação de versões e leitura da release (sem rede).
draw_suite_member(test_suite_ui HeadlessUi UpdateCheck test_update_check.cpp)

# Fecha os grupos (precisa vir depois de todos os draw_suite_test).
draw_finalize_suite(test_suite_engine "")
draw_finalize_suite(test_suite_net Qt6::Network draw_net)
draw_finalize_suite(test_suite_ui Qt6::Widgets draw_ui)
