# Fumaça das sondas de medição (F64, docs/GPU.md §8): cada sonda roda um cenário mínimo, só
# para pegar uma sonda que deixou de compilar de verdade, de abrir ou de aceitar os argumentos.
# O número medido continua fora do CTest; aqui basta sair com 0 em pouco tempo.
function(run_probe name)
    execute_process(COMMAND ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 60)
    if(NOT result STREQUAL "0")
        message(FATAL_ERROR "sonda ${name} falhou (${result}):\n${output}\n${error}")
    endif()
    message(STATUS "sonda ${name}: ok")
endfunction()

run_probe(view_bench_probe "${PROBE_VIEW_BENCH}" --smoke)
run_probe(stamp_gpu_probe "${PROBE_STAMP_GPU}" --smoke)
run_probe(oil_gpu_bench_probe "${PROBE_OIL_GPU}" 64 1)
run_probe(stroke_window_probe "${PROBE_STROKE_WINDOW}" 64 1)
run_probe(brush_cost_probe "${PROBE_BRUSH_COST}" 64 1 comum Caneta)
run_probe(move_bench_probe "${PROBE_MOVE_BENCH}" 1 64)
run_probe(move_window_probe "${PROBE_MOVE_WINDOW}" 1 256 1)
run_probe(gesture_window_probe "${PROBE_GESTURE_WINDOW}" 256 1)
run_probe(color_change_probe "${PROBE_COLOR_CHANGE}" 1)
set(library_folder "${CMAKE_CURRENT_BINARY_DIR}/brush_library_probe_data")
run_probe(brush_library_probe_criar "${PROBE_BRUSH_LIBRARY}" criar "${library_folder}" 2)
run_probe(brush_library_probe "${PROBE_BRUSH_LIBRARY}" abrir "${library_folder}")
run_probe(liquify_bench_probe "${PROBE_LIQUIFY_BENCH}")
run_probe(coop_commit_size_probe "${PROBE_COOP_COMMIT_SIZE}" --smoke)
run_probe(coop_determinism_probe "${PROBE_COOP_DETERMINISM}")
run_probe(coop_slow_link_probe "${PROBE_COOP_SLOW_LINK}" 0 0 1)
run_probe(coop_queue_probe "${PROBE_COOP_QUEUE}" --smoke)
run_probe(coop_session_probe "${PROBE_COOP_SESSION}" --smoke)
