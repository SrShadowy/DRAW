# DRAW: o mapa da build. Cada pasta de src/ lista as próprias fontes no seu CMakeLists.txt
# (target_sources); aqui ficam só os alvos e quem liga em quem:
#
#   draw_engine (core/ brush/ render/ io/ filters/, sem Qt)
#     └─ draw_net (net/, Qt Network)
#          └─ draw_ui (ui/ tools/ resources/, Qt Widgets)
#               └─ DRAW (main.cpp + cli/)
#
# Versão, padrão C++ e opções vêm do CMakeLists.txt da raiz.
if (WIN32)
    enable_language(RC)
endif()

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/forms)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Módulos em cmake/ (na raiz, junto do toolchain do Windows).
include(DrawCompileOptions)
include(DrawDependencies)
include(DrawWindows)

# Motor: C++ puro, sem Qt (G3).
add_library(draw_engine STATIC)
set_target_properties(draw_engine PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
# Determinismo entre plataformas (F14/C0): proibir a fusao a*b+c em FMA, unica fonte de divergencia
# medida entre builds (gcc/clang com avx2: ate 30 px com delta 1). Custo medido: gcc +1,7%, clang -5,5%.
# MSVC: /fp:precise sem /fp:contract ja nao contrai (VS 2022+); fica explicito.
if (MSVC)
    target_compile_options(draw_engine PRIVATE /fp:precise)
else()
    target_compile_options(draw_engine PRIVATE -ffp-contract=off)
endif()
target_include_directories(draw_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(draw_engine PUBLIC ZLIB::ZLIB)
if (OpenMP_CXX_FOUND)
    target_link_libraries(draw_engine PUBLIC OpenMP::OpenMP_CXX)
endif()

# Código de terceiros que vem no repositório.
add_subdirectory(third_party/monocypher)

# Draw Coop (F14): rede. Fora do motor (G3): Qt Network so aqui e em ui/.
add_library(draw_net STATIC)
target_include_directories(draw_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(draw_net PUBLIC draw_engine Qt6::Core Qt6::Network)
target_link_libraries(draw_net PRIVATE monocypher)
if(WIN32)
    target_link_libraries(draw_net PRIVATE ws2_32)   # shutdown() do coop_tcp_transport
endif()

# Interface inteira (janela principal, widgets, temas e ferramentas) numa biblioteca: o DRAW e os
# testes de interface ligam o MESMO codigo objeto. Antes cada teste recompilava ~265 fontes.
qt_add_library(draw_ui STATIC resources/draw_resources.qrc)
target_include_directories(draw_ui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(draw_ui PUBLIC draw_engine draw_net Qt6::Widgets Qt6::Svg Qt6::Network)
if (TARGET Qt6::OpenGLWidgets)
    target_link_libraries(draw_ui PRIVATE Qt6::OpenGLWidgets)
    target_compile_definitions(draw_ui PRIVATE DRAW_HAS_GL_SURFACE)
endif()
if (WIN32 AND TARGET Qt6::GuiPrivate)
    # WinTab (F59): setWinTabEnabled vive no cabeçalho privado QWindowsApplication. Sem esse pacote
    # (Qt sem os cabeçalhos privados) a opção não é compilada e wintab_support fica no-op.
    target_link_libraries(draw_ui PRIVATE Qt6::GuiPrivate)
endif()
# F37: a versão do app vem de um lugar só (project(DRAW_Suite VERSION ...) na raiz).
target_compile_definitions(draw_ui PUBLIC DRAW_APP_VERSION="${PROJECT_VERSION}")

# Fontes de cada alvo, pasta por pasta.
foreach(dir core brush render io filters net tools ui)
    add_subdirectory(src/${dir})
endforeach()

# O aplicativo.
qt_add_executable(DRAW
    MANUAL_FINALIZATION
    main.cpp
    src/cli/app_cli_runner.cpp
)
target_link_libraries(DRAW PRIVATE draw_ui)
if (WIN32)
    set_target_properties(DRAW PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
draw_add_windows_manifest(DRAW)
draw_add_windows_app_info(DRAW)
qt_finalize_executable(DRAW)

# Ferramentas locais de desenvolvimento. A pasta fica fora do git (.gitignore): entra no build só
# em quem a tem.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/devtools/CMakeLists.txt")
    add_subdirectory(devtools)
endif()

if (DRAW_BUILD_TESTS)
    add_subdirectory(tests)
endif()
