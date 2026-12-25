cmake_minimum_required(VERSION 3.20)

# A versão do DRAW mora só aqui: vira DRAW_APP_VERSION e a versão do DRAW.exe.
project(DRAW_Suite
    VERSION 0.2.26
    DESCRIPTION "Lightweight digital painting studio"
    HOMEPAGE_URL "https://github.com/SrShadowy/DRAW"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Define Release como padrão caso nenhum CMAKE_BUILD_TYPE seja fornecido
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Tipo de build (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
endif()

# Opções de compilação configuráveis
option(DRAW_ENABLE_NATIVE_ARCH "Otimizar especificamente para a arquitetura da CPU local (-march=native / /arch:AVX2)" OFF)
option(DRAW_BUILD_TESTS "Habilitar construção de testes automatizados" ON)

if(DRAW_BUILD_TESTS)
    enable_testing()
endif()

# Direciona executáveis compilados para a raiz do diretório de build
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# Módulos do projeto (flags, dependências, Windows, testes) e o toolchain do MinGW.
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

# O DRAW: bibliotecas, aplicativo e testes (mapa em Program/CMakeLists.txt).
add_subdirectory(Program)
