#!/usr/bin/env bash
# ==============================================================================
# DRAW: build para Windows x64 A PARTIR DO LINUX (cross-compilation)
#
# Gera o mesmo tipo de pacote portatil do build_windows.ps1, sem precisar de um
# Windows. Uso tipico (Arch: pacotes mingw-w64-gcc, cmake, ninja, curl, qt6-base;
# wine opcional para testes e smoke test):
#
#   Program/scripts/build_windows_cross.sh            # build + pacote + smoke test
#   Program/scripts/build_windows_cross.sh --tests    # tambem roda o CTest no Wine
#   Program/scripts/build_windows_cross.sh --only-tests  # so o CTest no Wine; nao mexe em dist/
#   Program/scripts/build_windows_cross.sh --clean    # descarta o build do DRAW
#
# Com o Inno Setup 7 em $DRAW_CROSS_HOME/innosetup (ou DRAW_ISCC apontando para o ISCC.exe) e o wine,
# gera tambem o instalador, a partir da mesma pasta do zip.
#
# Por que compilar o Qt aqui: o MinGW do Arch usa a UCRT, e o Qt oficial para MinGW
# e compilado contra a msvcrt. Misturar as duas C runtimes no mesmo processo
# corrompe memoria/arquivos. Por isso o qtbase (so os modulos que o DRAW usa), o qtsvg
# e a zlib sao compilados UMA vez com este mesmo toolchain e ficam em cache em
# $DRAW_CROSS_HOME (padrao ~/.local/share/draw-cross).
#
# A versao do Qt alvo e a MESMA do Qt do sistema: as ferramentas de build (moc,
# uic, rcc) vem do host (QT_HOST_PATH) e precisam ser da mesma versao.
# ==============================================================================
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TOOLCHAIN="$ROOT_DIR/cmake/mingw-w64-x86_64.cmake"
CROSS_HOME="${DRAW_CROSS_HOME:-$HOME/.local/share/draw-cross}"
TRIPLE="x86_64-w64-mingw32"
BUILD_DIR="$ROOT_DIR/build/Windows_Cross_Release"
# Testes em Debug: os testes do projeto verificam com assert(), e em Release (NDEBUG) o assert
# some JUNTO com a chamada que estiver dentro dele — os testes passariam sem testar nada.
TEST_BUILD_DIR="$ROOT_DIR/build/Windows_Cross_Debug"
DIST_DIR="$ROOT_DIR/dist/DRAW-Windows-x64-cross"
ZIP_PATH="$ROOT_DIR/dist/DRAW-Windows-x64-cross.zip"
SETUP_PATH="$ROOT_DIR/dist/DRAW-Windows-x64-cross-Setup.exe"
ISCC="${DRAW_ISCC:-$CROSS_HOME/innosetup/ISCC.exe}"
# Ferramentas de diagnostico (sonda de sessao do coop) em zip separado: nao vao para quem so usa o app.
TOOLS_ZIP_PATH="$ROOT_DIR/dist/DRAW-Windows-x64-cross-ferramentas.zip"
JOBS="${DRAW_JOBS:-$(nproc)}"   # DRAW_JOBS=4 para nao travar a maquina
TEST_JOBS="${DRAW_TEST_JOBS:-3}"  # testes ao mesmo tempo; o CTest nao junta dois do mesmo executavel

ZLIB_VERSION="1.4"
ZLIB_SHA256="02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584"

RUN_TESTS=0
ONLY_TESTS=0
CLEAN=0
SKIP_SMOKE=0
for arg in "$@"; do
    case "$arg" in
        --tests) RUN_TESTS=1 ;;
        --only-tests) ONLY_TESTS=1 ;;
        --clean) CLEAN=1 ;;
        --skip-smoke) SKIP_SMOKE=1 ;;
        -h|--help) sed -n '2,26p' "$0"; exit 0 ;;
        *) echo "Opcao desconhecida: $arg" >&2; exit 2 ;;
    esac
done

step() { printf '\n\033[33m>> %s\033[0m\n' "$*"; }
ok()   { printf '   \033[32m%s\033[0m\n' "$*"; }
fail() { printf '\033[31mERRO: %s\033[0m\n' "$*" >&2; exit 1; }

require() {
    command -v "$1" >/dev/null 2>&1 || fail "'$1' nao encontrado. $2"
}

# ------------------------------------------------------------------------------
step "[1/7] Conferindo ferramentas..."
require "$TRIPLE-g++" "Instale o mingw-w64-gcc."
require "$TRIPLE-objdump" "Instale o mingw-w64-binutils."
require cmake "Instale o cmake."
require ninja "Instale o ninja."
require curl "Instale o curl."
require sha256sum "Instale o coreutils."
QMAKE="$(command -v qmake6 || command -v qmake || true)"
[ -n "$QMAKE" ] || fail "Qt 6 do sistema nao encontrado (qmake6). Instale o qt6-base: ele fornece moc/uic/rcc."
QT_VERSION="$("$QMAKE" -query QT_VERSION)"
QT_HOST_PREFIX="$("$QMAKE" -query QT_HOST_PREFIX)"
[ -f "$QT_HOST_PREFIX/lib/cmake/Qt6HostInfo/Qt6HostInfoConfig.cmake" ] || \
    fail "Qt do sistema sem Qt6HostInfo em $QT_HOST_PREFIX (necessario para cross-compilar)."
QT_SERIES="${QT_VERSION%.*}"
QT_PREFIX="$CROSS_HOME/qt-$QT_VERSION-mingw-ucrt"
DEPS_PREFIX="$CROSS_HOME/mingw-prefix"
SRC_DIR="$CROSS_HOME/src"
ok "Qt alvo/host: $QT_VERSION  (host em $QT_HOST_PREFIX)"
ok "Cache: $CROSS_HOME"
mkdir -p "$SRC_DIR"

download_verified() {   # url destino sha256
    local url="$1" dest="$2" expected="$3"
    if [ ! -f "$dest" ] || ! echo "$expected  $dest" | sha256sum -c --status; then
        curl -fL --retry 3 -o "$dest" "$url"
    fi
    echo "$expected  $dest" | sha256sum -c --status || fail "SHA-256 nao confere para $dest"
}

# ------------------------------------------------------------------------------
step "[2/7] zlib $ZLIB_VERSION para MinGW (cache)..."
if [ ! -f "$DEPS_PREFIX/lib/libzs.a" ]; then
    download_verified "https://zlib.net/zlib-$ZLIB_VERSION.tar.gz" \
        "$SRC_DIR/zlib-$ZLIB_VERSION.tar.gz" "$ZLIB_SHA256"
    rm -rf "$SRC_DIR/zlib-$ZLIB_VERSION" "$SRC_DIR/zlib-build"
    tar -xzf "$SRC_DIR/zlib-$ZLIB_VERSION.tar.gz" -C "$SRC_DIR"
    cmake -S "$SRC_DIR/zlib-$ZLIB_VERSION" -B "$SRC_DIR/zlib-build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$DEPS_PREFIX" -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_TESTING=OFF >/dev/null
    ninja -C "$SRC_DIR/zlib-build" install >/dev/null
fi
ok "zlib: $DEPS_PREFIX/lib/libzs.a"

# ------------------------------------------------------------------------------
step "[3/7] qtbase + qtsvg $QT_VERSION para MinGW/UCRT (cache; a 1a vez leva alguns minutos)..."
if [ ! -f "$QT_PREFIX/lib/cmake/Qt6/Qt6Config.cmake" ]; then
    QT_TARBALL="qtbase-everywhere-src-$QT_VERSION.tar.xz"
    QT_URL="https://download.qt.io/official_releases/qt/$QT_SERIES/$QT_VERSION/submodules/$QT_TARBALL"
    QT_SHA256="$(curl -fsL "$QT_URL.sha256" | cut -d' ' -f1)"
    [ -n "$QT_SHA256" ] || fail "Nao foi possivel obter o SHA-256 de $QT_TARBALL."
    download_verified "$QT_URL" "$SRC_DIR/$QT_TARBALL" "$QT_SHA256"
    rm -rf "$SRC_DIR/qtbase-everywhere-src-$QT_VERSION" "$SRC_DIR/qtbase-build"
    tar -xJf "$SRC_DIR/$QT_TARBALL" -C "$SRC_DIR"
    # So o que o DRAW usa (Core, Gui, Widgets, Network). TLS pelo Schannel do Windows.
    cmake -S "$SRC_DIR/qtbase-everywhere-src-$QT_VERSION" -B "$SRC_DIR/qtbase-build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DQT_HOST_PATH="$QT_HOST_PREFIX" \
        -DQT_QMAKE_TARGET_MKSPEC=win32-g++ -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$QT_PREFIX" -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF \
        -DFEATURE_sql=OFF -DFEATURE_dbus=OFF -DFEATURE_testlib=OFF -DFEATURE_concurrent=OFF \
        -DFEATURE_xml=OFF -DFEATURE_printsupport=OFF >/dev/null
    ninja -C "$SRC_DIR/qtbase-build" -j "$JOBS" install
fi
# QtSvg: os icones de ferramenta (Program/src/ui/tool_panels/tool_icon_svgs.hpp) sao rasterizados com
# QSvgRenderer. Compilado por cima do qtbase acima (mesmo prefixo): o qt.toolchain.cmake dele ja
# encadeia o toolchain MinGW. So a Qt6Svg.dll e usada (sem plugin); o passo [5/7] a coleta.
if [ ! -f "$QT_PREFIX/lib/cmake/Qt6Svg/Qt6SvgConfig.cmake" ]; then
    SVG_TARBALL="qtsvg-everywhere-src-$QT_VERSION.tar.xz"
    SVG_URL="https://download.qt.io/official_releases/qt/$QT_SERIES/$QT_VERSION/submodules/$SVG_TARBALL"
    SVG_SHA256="$(curl -fsL "$SVG_URL.sha256" | cut -d' ' -f1)"
    [ -n "$SVG_SHA256" ] || fail "Nao foi possivel obter o SHA-256 de $SVG_TARBALL."
    download_verified "$SVG_URL" "$SRC_DIR/$SVG_TARBALL" "$SVG_SHA256"
    rm -rf "$SRC_DIR/qtsvg-everywhere-src-$QT_VERSION" "$SRC_DIR/qtsvg-build"
    tar -xJf "$SRC_DIR/$SVG_TARBALL" -C "$SRC_DIR"
    cmake -S "$SRC_DIR/qtsvg-everywhere-src-$QT_VERSION" -B "$SRC_DIR/qtsvg-build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$QT_PREFIX/lib/cmake/Qt6/qt.toolchain.cmake" \
        -DQT_HOST_PATH="$QT_HOST_PREFIX" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$QT_PREFIX" -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF >/dev/null
    ninja -C "$SRC_DIR/qtsvg-build" -j "$JOBS" install
fi
ok "Qt: $QT_PREFIX (qtbase + qtsvg)"

# ------------------------------------------------------------------------------
step "[4/7] Compilando o DRAW para Windows..."
if [ "$CLEAN" -eq 1 ]; then
    rm -rf "$BUILD_DIR" "$TEST_BUILD_DIR"
fi
export DRAW_CROSS_FIND_ROOTS="$QT_PREFIX;$DEPS_PREFIX"
configure_draw() {   # diretorio tipo_de_build testes(ON/OFF) [args extras...]
    local dir="$1" type="$2" tests="$3"
    shift 3
    cmake -S "$ROOT_DIR" -B "$dir" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DQT_HOST_PATH="$QT_HOST_PREFIX" \
        -DCMAKE_PREFIX_PATH="$QT_PREFIX;$DEPS_PREFIX" -DCMAKE_BUILD_TYPE="$type" \
        -DZLIB_INCLUDE_DIR="$DEPS_PREFIX/include" -DZLIB_LIBRARY="$DEPS_PREFIX/lib/libzs.a" \
        -DDRAW_BUILD_TESTS="$tests" "$@" >/dev/null
}
# Onde ficam as DLLs do Qt e do MinGW (para o pacote e para os testes).
SEARCH_DIRS=("$QT_PREFIX/bin" "/usr/$TRIPLE/bin" "/usr/$TRIPLE/lib")
for gcc_dir in /usr/lib/gcc/$TRIPLE/*/; do SEARCH_DIRS+=("$gcc_dir"); done

run_wine_tests() {
    step "[6b] Testes (Debug, asserts ativos) no Wine..."
    require wine "Instale o wine para rodar os testes."
    configure_draw "$TEST_BUILD_DIR" Debug ON -DCMAKE_CROSSCOMPILING_EMULATOR=wine
    ninja -C "$TEST_BUILD_DIR" -j "$JOBS"
    export WINEDEBUG=-all WINEPATH="$QT_PREFIX/bin;$(printf '%s;' "${SEARCH_DIRS[@]}")"
    # O Wine descarta as variaveis QT_* do Linux; com o prefixo WINE elas passam. Sem isto a suite abria
    # janelas de verdade, e o foco ou outra janela por cima derrubava testes ao acaso.
    export WINEQT_PLUGIN_PATH="$QT_PREFIX/plugins"
    # Um Wine parado, aberto durante a suite: sem ele cada teste sobe os servicos do Wine e o CTest
    # espera eles fecharem, ~5 s por teste. Ele sai sozinho quando a entrada dele fecha.
    coproc WINE_HOLD { exec wine cmd /c "set /p x=" >/dev/null 2>&1; }
    local hold_pid="$WINE_HOLD_PID" hold_in="${WINE_HOLD[1]}"
    WINEQT_QPA_PLATFORM=offscreen \
        ctest --test-dir "$TEST_BUILD_DIR" -j "$TEST_JOBS" --output-on-failure --timeout 300 || \
        fail "Testes falharam no Wine."
    # Sem janela nao ha OpenGL no Windows e estes se pulam: rodam de novo com janela.
    WINEQT_QPA_PLATFORM=windows \
        ctest --test-dir "$TEST_BUILD_DIR" -R '^Gpu(Surface|ResidentUi)$' --output-on-failure --timeout 300 || \
        fail "Testes da placa de video falharam no Wine."
    exec {hold_in}>&-
    wait "$hold_pid" || true
}

if [ "$ONLY_TESTS" -eq 1 ]; then
    run_wine_tests
    ok "Testes no Wine passaram (pacote nao refeito)."
    exit 0
fi

configure_draw "$BUILD_DIR" Release OFF
ninja -C "$BUILD_DIR" -j "$JOBS" DRAW
ok "Binario: $BUILD_DIR/DRAW.exe"

# ------------------------------------------------------------------------------
step "[5/7] Montando pasta portatil..."
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"
cp "$BUILD_DIR/DRAW.exe" "$DIST_DIR/"
# Plugins que o DRAW carrega em tempo de execucao (equivalente ao windeployqt).
for plugin in platforms/qwindows.dll styles/qmodernwindowsstyle.dll \
              imageformats/qgif.dll imageformats/qico.dll imageformats/qjpeg.dll \
              tls/qschannelbackend.dll tls/qcertonlybackend.dll \
              networkinformation/qnetworklistmanager.dll; do
    if [ -f "$QT_PREFIX/plugins/$plugin" ]; then
        mkdir -p "$DIST_DIR/$(dirname "$plugin")"
        cp "$QT_PREFIX/plugins/$plugin" "$DIST_DIR/$plugin"
    fi
done
# Fechamento de DLLs: tudo que os binarios importam e existe no Qt ou no MinGW.
for _round in 1 2 3 4 5 6 7 8; do
    changed=0
    while IFS= read -r -d '' binary; do
        while read -r dll; do
            [ -f "$DIST_DIR/$dll" ] && continue
            for dir in "${SEARCH_DIRS[@]}"; do
                if [ -f "$dir/$dll" ]; then
                    cp "$dir/$dll" "$DIST_DIR/$dll"
                    changed=1
                    break
                fi
            done
        done < <("$TRIPLE-objdump" -p "$binary" | sed -n 's/^\s*DLL Name: //p')
    done < <(find "$DIST_DIR" \( -name '*.exe' -o -name '*.dll' \) -print0)
    [ "$changed" -eq 0 ] && break
done
ok "$(find "$DIST_DIR" -name '*.dll' | wc -l) DLLs no pacote"
# Sem simbolos de depuracao no pacote: menor, e sem secoes .debug_* que antivirus estranham.
# --strip-debug mantem a tabela de simbolos exportados que as DLLs precisam.
find "$DIST_DIR" \( -name '*.exe' -o -name '*.dll' \) -exec "$TRIPLE-strip" --strip-debug {} +
ok "Simbolos de depuracao removidos ($(du -sh "$DIST_DIR" | cut -f1))"

# ------------------------------------------------------------------------------
step "[6/7] Smoke test no Wine (sem Qt/MinGW no caminho)..."
if [ "$SKIP_SMOKE" -eq 1 ] || ! command -v wine >/dev/null 2>&1; then
    ok "Ignorado (sem wine ou --skip-smoke)."
else
    # "windows" e o unico modo que o pacote leva, e o que se quer provar; o --bench nao abre janela.
    (cd "$DIST_DIR" && WINEDEBUG=-all WINEPATH="" WINEQT_QPA_PLATFORM=windows \
        wine ./DRAW.exe --bench small >/dev/null 2>&1) || \
        fail "DRAW.exe nao executou no Wine com PATH minimo: DLL ou plugin faltando no pacote."
    ok "DRAW.exe --bench small executou sem dependencias externas."
fi

if [ "$RUN_TESTS" -eq 1 ]; then
    run_wine_tests
fi

# ------------------------------------------------------------------------------
step "[7/7] Gerando zip..."
rm -f "$ZIP_PATH" "$TOOLS_ZIP_PATH"
(cd "$(dirname "$DIST_DIR")" && python3 -m zipfile -c "$ZIP_PATH" "$(basename "$DIST_DIR")")
ok "$ZIP_PATH ($(du -h "$ZIP_PATH" | cut -f1))"
rm -f "$SETUP_PATH"
if [ -f "$ISCC" ] && command -v wine >/dev/null 2>&1; then
    WINEDEBUG=-all wine "$ISCC" /Qp "/DSourceDir=$(winepath -w "$DIST_DIR")" \
        "/DOutputDir=$(winepath -w "$(dirname "$SETUP_PATH")")" "/DOutputName=$(basename "$SETUP_PATH" .exe)" \
        "$(winepath -w "$ROOT_DIR/Program/resources/windows/draw_setup.iss")" || fail "O Inno Setup falhou."
    ok "$SETUP_PATH ($(du -h "$SETUP_PATH" | cut -f1))"
else
    ok "Instalador nao gerado (sem o Inno Setup em $ISCC ou sem wine)."
fi
# Sonda de sessao real (Linux x Windows na LAN/VPN), do build de testes (--tests). FORA do zip do app:
# um programa de console que abre conexoes e o tipo de coisa que antivirus marcam. Para usar, extrair
# na pasta do DRAW (usa as mesmas DLLs).
if [ -f "$TEST_BUILD_DIR/coop_session_probe.exe" ]; then
    TOOLS_DIR="$(mktemp -d)"
    cp "$TEST_BUILD_DIR/coop_session_probe.exe" "$TOOLS_DIR/"
    "$TRIPLE-strip" --strip-debug "$TOOLS_DIR/coop_session_probe.exe"
    (cd "$TOOLS_DIR" && python3 -m zipfile -c "$TOOLS_ZIP_PATH" coop_session_probe.exe)
    rm -rf "$TOOLS_DIR"
    ok "$TOOLS_ZIP_PATH (separado do app)"
fi
printf '\n\033[32mSUCESSO: pacote Windows gerado a partir do Linux em %s\033[0m\n' "$DIST_DIR"
