# Flags de compilação e arquitetura alvo (valem para tudo abaixo de Program/).
# standard : sem -march (herda o default do compilador; no MinGW do Qt = nocona/SSE3)
# baseline : x86-64 puro (SSE2), piso da ABI 64-bit; nenhuma instrucao SSE3+
# sse4     : x86-64-v2 (SSE4.2/POPCNT)
# avx2     : x86-64-v3 (AVX2/FMA/BMI2)
# native   : -march=native (NAO distribuir: depende da CPU que compilou)
set(DRAW_ARCH_TARGET "standard" CACHE STRING "Arquitetura alvo: standard, baseline, sse4, avx2, native")

if (MSVC)
    add_compile_options(/O2 /Oi /Ot /W3)
    # MSVC x64 ja usa SSE2 como piso; /arch so sobe o teto.
    if (DRAW_ARCH_TARGET STREQUAL "avx2" OR DRAW_ENABLE_NATIVE_ARCH)
        add_compile_options(/arch:AVX2)
    endif()
else()
    add_compile_options(-O3 -Wall -Wextra -Wno-unused-parameter)
    if (DRAW_ARCH_TARGET STREQUAL "avx2")
        add_compile_options(-march=x86-64-v3)
    elseif (DRAW_ARCH_TARGET STREQUAL "sse4")
        add_compile_options(-march=x86-64-v2)
    elseif (DRAW_ARCH_TARGET STREQUAL "baseline")
        # Piso da ABI x86-64: garante ausencia de SSE3/SSSE3/SSE4/AVX mesmo que o
        # compilador tenha sido construido com -march mais alto (nocona no MinGW do Qt).
        add_compile_options(-march=x86-64)
    elseif (DRAW_ARCH_TARGET STREQUAL "native" OR DRAW_ENABLE_NATIVE_ARCH)
        add_compile_options(-march=native)
    endif()
endif()
