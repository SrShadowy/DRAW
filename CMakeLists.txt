cmake_minimum_required(VERSION 3.20)

project(DRAW_Suite
    VERSION 0.2.19
    DESCRIPTION "Lightweight digital painting studio"
    HOMEPAGE_URL "https://github.com/SrShadowy/DRAW"
    LANGUAGES CXX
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

# Adiciona o aplicativo principal DRAW (Qt 6)
add_subdirectory(Program)
