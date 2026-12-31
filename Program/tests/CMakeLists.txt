# Testes do DRAW. Quase todos vivem em 3 executáveis de grupo, um arquivo de cadastro cada:
#   suite_engine.cmake → test_suite_engine (motor, sem Qt)
#   suite_net.cmake    → test_suite_net    (Draw Coop)
#   suite_ui.cmake     → test_suite_ui     (interface)
# own_executables.cmake: os que compilam fontes de src/ direto e os medidores fora do CTest.
# As funções (draw_suite_member, draw_suite_test, draw_suite_group, draw_add_test) estão em
# cmake/DrawTestSuites.cmake (na raiz).
include(DrawTestSuites)

include(suite_engine.cmake)
include(suite_net.cmake)
include(suite_ui.cmake)
include(own_executables.cmake)

# Fecha os grupos (depois de todos os cadastros).
draw_finalize_suite(test_suite_engine "")
draw_finalize_suite(test_suite_net Qt6::Network draw_net)
draw_finalize_suite(test_suite_ui Qt6::Widgets draw_ui)

# Compara a maior parada com e sem a fila: outro teste ao lado disputa o processador e inverte a conta.
set_tests_properties(CoopStrokeQueueUi PROPERTIES RUN_SERIAL TRUE)
