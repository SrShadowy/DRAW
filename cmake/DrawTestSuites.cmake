# Funções dos testes: executável próprio (draw_add_test) e grupos (draw_suite_*).
# Incluído por Program/tests/CMakeLists.txt; CMAKE_CURRENT_SOURCE_DIR é a pasta tests/.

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

# Segunda rodada de um teste do grupo com a vista do canvas pela placa de vídeo (F64a, BETA): a
# entrada `<Nome>.Gpu` roda o MESMO teste com DRAW_GPU_VIEW=1. Serve para os testes que olham a
# tela; sem OpenGL na máquina a vista cai no caminho de sempre e a rodada repete a primeira.
# MALLOC_PERTURB_ (glibc; os outros sistemas ignoram) sobrescreve a memória liberada: usar a placa
# depois de ela ter sido desmontada, ao fechar, derruba o teste em vez de passar por sorte.
function(draw_suite_gpu_variant SUITE)
    foreach(name IN LISTS ARGN)
        add_test(NAME ${name}.Gpu COMMAND ${SUITE} ${name})
        set_tests_properties(${name}.Gpu PROPERTIES RESOURCE_LOCK ${SUITE}
                             ENVIRONMENT "DRAW_GPU_VIEW=1;MALLOC_PERTURB_=165")
    endforeach()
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
