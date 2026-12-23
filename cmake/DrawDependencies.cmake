# Dependências externas: Qt 6, OpenMP e zlib.
find_package(QT NAMES Qt6 REQUIRED COMPONENTS Widgets Network Svg)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network Svg)
# Canvas como superfície da placa (F64b, BETA). Sem o módulo, o DRAW compila sem ela.
find_package(Qt6 QUIET COMPONENTS OpenGLWidgets)
if (WIN32)
    # WinTab (F59): QWindowsApplication vem do pacote privado do módulo Gui, que o Qt instala à
    # parte. O Qt oficial o traz; se faltar, o DRAW compila sem a opção (wintab_support vira no-op).
    find_package(Qt6 QUIET COMPONENTS GuiPrivate)
endif()

find_package(OpenMP)
if (OpenMP_CXX_FOUND)
    add_compile_options(${OpenMP_CXX_FLAGS})
endif()

# Suporte a ZLIB: no MinGW/Windows, zlib reside frequentemente no sysroot do compilador (x86_64-w64-mingw32)
if (MINGW)
    get_filename_component(_MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(_MINGW_ROOT_DIR "${_MINGW_BIN_DIR}" DIRECTORY)
    set(_MINGW_SYSROOT "${_MINGW_ROOT_DIR}/x86_64-w64-mingw32")
    if (EXISTS "${_MINGW_SYSROOT}/include/zlib.h")
        list(APPEND CMAKE_PREFIX_PATH "${_MINGW_SYSROOT}")
        set(ZLIB_ROOT "${_MINGW_SYSROOT}")
        if (NOT ZLIB_INCLUDE_DIR OR ZLIB_INCLUDE_DIR MATCHES "-NOTFOUND")
            set(ZLIB_INCLUDE_DIR "${_MINGW_SYSROOT}/include" CACHE PATH "Caminho dos headers do Zlib" FORCE)
        endif()
        if (NOT ZLIB_LIBRARY OR ZLIB_LIBRARY MATCHES "-NOTFOUND" OR ZLIB_LIBRARY_RELEASE MATCHES "-NOTFOUND")
            set(ZLIB_LIBRARY "${_MINGW_SYSROOT}/lib/libz.a" CACHE FILEPATH "Biblioteca Zlib" FORCE)
            set(ZLIB_LIBRARY_RELEASE "${_MINGW_SYSROOT}/lib/libz.a" CACHE FILEPATH "Biblioteca Zlib Release" FORCE)
        endif()
    endif()
endif()
find_package(ZLIB REQUIRED)
