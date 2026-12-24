# Testes que compilam fontes de src/ direto, sem as bibliotecas (provam que não dependem delas), e
# os medidores que não são testes do CTest.
set(DRAW_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src)

# Ferramenta de seleção sem a biblioteca de interface. F23f: a varinha usa a detecção do balde
# (C++ puro, sem Qt), que vem junto.
set(SELECTION_TOOL_TEST_SOURCES
    ${DRAW_SRC}/tools/selection_tool.cpp
    ${DRAW_SRC}/tools/bucket_tool.cpp
    ${DRAW_SRC}/tools/bucket_detect.cpp
    ${DRAW_SRC}/tools/bucket_fill_mask.cpp
    ${DRAW_SRC}/tools/bucket_fill_writer.cpp
    ${DRAW_SRC}/tools/polygon_coverage.cpp
    ${DRAW_SRC}/tools/bucket_source.cpp
)

# Ferramentas sem Qt e sem a biblioteca de interface (mover e seleção): um executável só, que
# compila as fontes de tools/ direto, e uma entrada no CTest.
draw_suite_member(test_suite_tools ToolsNoQt MoveTool test_move_tool.cpp)
draw_suite_member(test_suite_tools ToolsNoQt SelectionCombine test_selection_combine.cpp)
draw_finalize_suite(test_suite_tools "")
target_sources(test_suite_tools PRIVATE
    ${DRAW_SRC}/tools/move_tool.cpp
    ${DRAW_SRC}/tools/move_tool_step.cpp
    ${SELECTION_TOOL_TEST_SOURCES}
)

# Ponte Qt da importação de pincéis (só Qt Gui, sem Widgets nem a biblioteca de interface): PNG das
# pontas + presets do .abr (a ponta recarregada do PNG é idêntica à máscara) e pontas/presets do
# GIMP/Krita (SPEC-006). Os dois testes dividem um executável (as fontes de src/ui/brush compilam
# uma vez só) e uma entrada no CTest.
draw_suite_group(test_suite_brush_import BrushImport
    AbrImport test_abr_import.cpp
    KritaBrushImport test_krita_brush_import.cpp)
draw_finalize_suite(test_suite_brush_import Qt6::Gui)
target_sources(test_suite_brush_import PRIVATE
    ${DRAW_SRC}/ui/brush/abr_brush_import.cpp
    ${DRAW_SRC}/ui/brush/brush_import.cpp
    ${DRAW_SRC}/ui/brush/kpp_brush_import.cpp
    ${DRAW_SRC}/ui/brush/kpp_dynamics.cpp
    ${DRAW_SRC}/ui/brush/brush_texture_qt.cpp
    ${DRAW_SRC}/ui/brush/bundle_brush_import.cpp
    ${DRAW_SRC}/ui/qt_bridge/brush_tip_qt_adapter.cpp
)

draw_add_test(test_golden_replay GoldenReplay Qt6::Gui
    golden/test_golden_replay.cpp
    ${DRAW_SRC}/ui/qt_bridge/qt_raster_codec.cpp
)
# Caminho ABSOLUTO dos goldens versionados. O relativo antigo ("Program/tests/golden") resolvia
# dentro de build/ e o teste gerava as proprias referencias (F13/E4, achado de 2026-12-05).
target_compile_definitions(test_golden_replay PRIVATE
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
)

draw_add_test(test_memory_pruning MemoryPruning Qt6::Gui
    test_memory_pruning.cpp
    ${SELECTION_TOOL_TEST_SOURCES}
    ${DRAW_SRC}/ui/qt_bridge/qt_raster_codec.cpp
)

# F12 — atalhos personalizados. Nivel puro: tabela acao -> 3 combinacoes + apendice do settings.bin.
draw_add_test(test_shortcut_registry ShortcutRegistry Qt6::Gui
    test_shortcut_registry.cpp
    ${DRAW_SRC}/ui/shortcuts/shortcut_actions.cpp
    ${DRAW_SRC}/ui/shortcuts/shortcut_registry.cpp
)

# F22 — medidor do liquify (tempo por evento, aplicar e pico de memória). NAO e teste do CTest.
add_executable(liquify_bench_probe liquify_bench_probe.cpp)
target_include_directories(liquify_bench_probe PRIVATE ${DRAW_SRC})
target_link_libraries(liquify_bench_probe PRIVATE draw_engine)
set_target_properties(liquify_bench_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# F14/C0 — medidor de determinismo entre plataformas. NAO e teste do CTest: imprime hashes de pixel
# para comparar Linux x Windows (ver .agentes/ROADMAP.md, F14).
add_executable(coop_determinism_probe coop/coop_determinism_probe.cpp)
target_include_directories(coop_determinism_probe PRIVATE ${DRAW_SRC})
target_link_libraries(coop_determinism_probe PRIVATE draw_engine)
set_target_properties(coop_determinism_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_definitions(coop_determinism_probe PRIVATE
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
)
if (OpenMP_CXX_FOUND)
    target_link_libraries(coop_determinism_probe PRIVATE OpenMP::OpenMP_CXX)
endif()

# Draw Coop — peso de um commit na rede (hoje e formatos candidatos). NAO e teste do CTest.
add_executable(coop_commit_size_probe coop/coop_commit_size_probe.cpp)
target_include_directories(coop_commit_size_probe PRIVATE ${DRAW_SRC})
target_link_libraries(coop_commit_size_probe PRIVATE draw_net)
set_target_properties(coop_commit_size_probe PROPERTIES AUTOUIC OFF AUTORCC OFF)

# Draw Coop — sala por um fio lento simulado (banda e atraso): atraso do cursor durante um envio
# pesado. NAO e teste do CTest.
add_executable(coop_slow_link_probe coop/coop_slow_link_probe.cpp)
target_include_directories(coop_slow_link_probe PRIVATE ${DRAW_SRC})
target_link_libraries(coop_slow_link_probe PRIVATE draw_net Qt6::Network)
set_target_properties(coop_slow_link_probe PROPERTIES AUTOUIC OFF AUTORCC OFF)

# Draw Coop — o que a fila da sala carrega (volta para quem pintou, desfazeres seguidos) pelo mesmo
# fio lento. NAO e teste do CTest.
add_executable(coop_queue_probe coop/coop_queue_probe.cpp)
target_include_directories(coop_queue_probe PRIVATE ${DRAW_SRC})
target_link_libraries(coop_queue_probe PRIVATE draw_net Qt6::Network)
set_target_properties(coop_queue_probe PROPERTIES AUTOUIC OFF AUTORCC OFF)

# F14 — sonda de sessao REAL entre maquinas (Linux x Windows na LAN/VPN). NAO e teste do CTest:
# o visitante compara a previa de cada traco ao soltar com o resultado oficial do anfitriao.
add_executable(coop_session_probe coop/coop_session_probe.cpp)
target_include_directories(coop_session_probe PRIVATE ${DRAW_SRC})
target_link_libraries(coop_session_probe PRIVATE draw_net Qt6::Network)
set_target_properties(coop_session_probe PROPERTIES AUTOUIC OFF AUTORCC OFF)

# Sonda de medição do Mover (não é teste do CTest): tempo e pico de memória com camadas cheias.
add_executable(move_bench_probe move_bench_probe.cpp ${DRAW_SRC}/tools/move_tool.cpp ${DRAW_SRC}/tools/move_tool_step.cpp)
target_include_directories(move_bench_probe PRIVATE ${DRAW_SRC})
target_link_libraries(move_bench_probe PRIVATE draw_engine)
set_target_properties(move_bench_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição do Mover na tela de verdade (não é teste do CTest): deslocar, compor e pintar.
add_executable(move_window_probe move_window_probe.cpp)
target_include_directories(move_window_probe PRIVATE ${DRAW_SRC})
target_link_libraries(move_window_probe PRIVATE draw_ui)
set_target_properties(move_window_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição do Liquify, do nó do Linework e das setas na tela de verdade (não é teste do CTest).
add_executable(gesture_window_probe gesture_window_probe.cpp)
target_include_directories(gesture_window_probe PRIVATE ${DRAW_SRC})
target_link_libraries(gesture_window_probe PRIVATE draw_ui)
set_target_properties(gesture_window_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição da troca de cor na janela inteira (não é teste do CTest): o clique e as paradas depois dele.
add_executable(color_change_probe color_change_probe.cpp)
target_include_directories(color_change_probe PRIVATE ${DRAW_SRC})
target_link_libraries(color_change_probe PRIVATE draw_ui)
set_target_properties(color_change_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição da tela (não é teste do CTest): montar a vista do canvas pelo caminho de sempre
# contra a placa de vídeo (CanvasGpuView), com a diferença entre as duas imagens.
add_executable(view_bench_probe view_bench_probe.cpp)
target_include_directories(view_bench_probe PRIVATE ${DRAW_SRC})
target_link_libraries(view_bench_probe PRIVATE draw_ui)
set_target_properties(view_bench_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição do carimbo (não é teste do CTest): um carimbo pelo motor contra um protótipo do
# mesmo carimbo pela placa de vídeo, com a diferença de pixels (F64d).
add_executable(stamp_gpu_probe stamp_gpu_probe.cpp)
target_include_directories(stamp_gpu_probe PRIVATE ${DRAW_SRC})
target_link_libraries(stamp_gpu_probe PRIVATE draw_engine Qt6::Gui)
set_target_properties(stamp_gpu_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição do Óleo Real (não é teste do CTest): o traço pelo motor de sempre contra o
# carimbo pela placa de vídeo (F64d), em folha grande.
add_executable(oil_gpu_bench_probe oil_gpu_bench_probe.cpp)
target_include_directories(oil_gpu_bench_probe PRIVATE ${DRAW_SRC})
target_link_libraries(oil_gpu_bench_probe PRIVATE draw_ui)
set_target_properties(oil_gpu_bench_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição do traço na tela de verdade (não é teste do CTest): onde vai o tempo de cada
# evento da caneta (motor, composição, pintura), com o carimbo e a vista no processador ou na placa.
add_executable(stroke_window_probe stroke_window_probe.cpp)
target_include_directories(stroke_window_probe PRIVATE ${DRAW_SRC})
target_link_libraries(stroke_window_probe PRIVATE draw_ui)
set_target_properties(stroke_window_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição do custo de cada pincel de fábrica no processador (não é teste do CTest): diz
# em que ordem vale levar os pincéis para a placa de vídeo (docs/GPU.md, P5).
add_executable(brush_cost_probe brush_cost_probe.cpp)
target_include_directories(brush_cost_probe PRIVATE ${DRAW_SRC})
target_link_libraries(brush_cost_probe PRIVATE draw_ui)
set_target_properties(brush_cost_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Sonda de medição da biblioteca de pincéis (não é teste do CTest): abrir o programa com centenas deles.
add_executable(brush_library_probe brush_library_probe.cpp)
target_include_directories(brush_library_probe PRIVATE ${DRAW_SRC})
target_link_libraries(brush_library_probe PRIVATE draw_ui)
set_target_properties(brush_library_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Fumaça das sondas de medição (F64, docs/GPU.md §8): uma entrada só no CTest que executa cada
# sonda num cenário mínimo e falha se alguma deixou de abrir, de aceitar os argumentos ou de sair
# com 0. O número medido (e as rodadas longas) continua fora da suíte.
add_test(NAME ProbesSmoke COMMAND ${CMAKE_COMMAND}
    -DPROBE_VIEW_BENCH=$<TARGET_FILE:view_bench_probe>
    -DPROBE_STAMP_GPU=$<TARGET_FILE:stamp_gpu_probe>
    -DPROBE_OIL_GPU=$<TARGET_FILE:oil_gpu_bench_probe>
    -DPROBE_STROKE_WINDOW=$<TARGET_FILE:stroke_window_probe>
    -DPROBE_BRUSH_COST=$<TARGET_FILE:brush_cost_probe>
    -DPROBE_MOVE_BENCH=$<TARGET_FILE:move_bench_probe>
    -DPROBE_MOVE_WINDOW=$<TARGET_FILE:move_window_probe>
    -DPROBE_GESTURE_WINDOW=$<TARGET_FILE:gesture_window_probe>
    -DPROBE_COLOR_CHANGE=$<TARGET_FILE:color_change_probe>
    -DPROBE_BRUSH_LIBRARY=$<TARGET_FILE:brush_library_probe>
    -DPROBE_LIQUIFY_BENCH=$<TARGET_FILE:liquify_bench_probe>
    -DPROBE_COOP_COMMIT_SIZE=$<TARGET_FILE:coop_commit_size_probe>
    -DPROBE_COOP_DETERMINISM=$<TARGET_FILE:coop_determinism_probe>
    -DPROBE_COOP_SLOW_LINK=$<TARGET_FILE:coop_slow_link_probe>
    -DPROBE_COOP_QUEUE=$<TARGET_FILE:coop_queue_probe>
    -DPROBE_COOP_SESSION=$<TARGET_FILE:coop_session_probe>
    -P ${CMAKE_CURRENT_SOURCE_DIR}/probes_smoke.cmake)
set_tests_properties(ProbesSmoke PROPERTIES TIMEOUT 180)
