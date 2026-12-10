# ==============================================================================
# CMake Toolchain para Cross-Compilation do Linux para Windows (MinGW-w64 x86_64)
# ==============================================================================
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(TOOLCHAIN_PREFIX x86_64-w64-mingw32)

set(CMAKE_C_COMPILER ${TOOLCHAIN_PREFIX}-gcc)
set(CMAKE_CXX_COMPILER ${TOOLCHAIN_PREFIX}-g++)
set(CMAKE_RC_COMPILER ${TOOLCHAIN_PREFIX}-windres)

set(CMAKE_FIND_ROOT_PATH 
    /usr/${TOOLCHAIN_PREFIX}
    /usr/lib/gcc/${TOOLCHAIN_PREFIX}
)

# Prefixos extras compilados para o alvo (Qt, zlib...), separados por ';'. Via ambiente porque
# o toolchain e relido nos try_compile, onde variaveis de cache nao chegam.
# Usado por Program/scripts/build_windows_cross.sh.
if (DEFINED ENV{DRAW_CROSS_FIND_ROOTS})
    list(APPEND CMAKE_FIND_ROOT_PATH $ENV{DRAW_CROSS_FIND_ROOTS})
endif()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
