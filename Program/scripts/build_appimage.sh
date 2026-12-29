#!/usr/bin/env bash
# ==============================================================================
# Script de Build do AppImage Oficial do DRAW (Linux x86-64)
# Gera 3 variantes: Padrão (x86-64 baseline), SSE4 (x86-64-v2) e AVX2 (x86-64-v3)
# ==============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ -f "${SCRIPT_DIR}/CMakeLists.txt" ]; then
    ROOT_DIR="${SCRIPT_DIR}"
elif [ -f "${SCRIPT_DIR}/../../CMakeLists.txt" ]; then
    ROOT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"
else
    ROOT_DIR="$(pwd)"
fi

DIST_DIR="${ROOT_DIR}/dist"
CACHE_DIR="${HOME}/.cache/draw_packaging_tools"

mkdir -p "${DIST_DIR}" "${CACHE_DIR}"

# 1. Parsing de argumentos
TARGETS=()
while [[ $# -gt 0 ]]; do
    case "$1" in
        --target)
            TARGETS+=("$2")
            shift 2
            ;;
        --standard)
            TARGETS+=("standard")
            shift
            ;;
        --sse4)
            TARGETS+=("sse4")
            shift
            ;;
        --avx2)
            TARGETS+=("avx2")
            shift
            ;;
        --all)
            TARGETS=("standard" "sse4" "avx2")
            shift
            ;;
        -h|--help)
            echo "Uso: $0 [OPÇÕES]"
            echo "Gera os 3 AppImages portáteis do DRAW para Linux."
            echo ""
            echo "Opções:"
            echo "  --all                 Gera os 3 AppImages (padrão, sse4, avx2) [PADRÃO]"
            echo "  --target <tipo>       Gera apenas um tipo: standard, sse4 ou avx2"
            echo "  --standard            Gera apenas a build padrão universal x86-64"
            echo "  --sse4                Gera apenas a build otimizada para SSE4.2 (x86-64-v2)"
            echo "  --avx2                Gera apenas a build ultra-rápida para AVX2 (x86-64-v3)"
            exit 0
            ;;
        *)
            echo "Opção desconhecida: $1"
            echo "Execute $0 --help para ajuda."
            exit 1
            ;;
    esac
done

if [ ${#TARGETS[@]} -eq 0 ]; then
    TARGETS=("standard" "sse4" "avx2")
fi

echo "============================================================"
echo "  DRAW: Gerador de AppImages Multi-Arquitetura"
echo "  Alvos: ${TARGETS[*]}"
echo "============================================================"

# 2. Resolução de ferramentas (com validação estrita de binário ELF)
ensure_tool() {
    local name="$1"
    local url="$2"
    local dest="${CACHE_DIR}/${name}"

    if [ -f "${dest}" ] && file "${dest}" | grep -qE "ELF|executable"; then
        chmod +x "${dest}"
        return 0
    fi

    echo "  -> Baixando ${name}..."
    rm -f "${dest}"
    if ! curl -fSL --retry 3 --retry-delay 2 -o "${dest}" "${url}"; then
        echo "AVISO: Falha ao baixar de ${url}."
        rm -f "${dest}"
        return 1
    fi

    if ! file "${dest}" | grep -qE "ELF|executable"; then
        echo "ERRO: O arquivo baixado em ${dest} não é um executável ELF válido."
        rm -f "${dest}"
        return 1
    fi
    chmod +x "${dest}"
    return 0
}

LINUXDEPLOY="${CACHE_DIR}/linuxdeploy-x86_64.AppImage"
PLUGIN_QT="${CACHE_DIR}/linuxdeploy-plugin-qt-x86_64.AppImage"

if [ ! -f "${LINUXDEPLOY}" ] || ! file "${LINUXDEPLOY}" | grep -qE "ELF|executable"; then
    ensure_tool "linuxdeploy-x86_64.AppImage" \
        "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" || \
    ensure_tool "linuxdeploy-x86_64.AppImage" \
        "https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20240109-1/linuxdeploy-x86_64.AppImage"
fi

if [ ! -f "${PLUGIN_QT}" ] || ! file "${PLUGIN_QT}" | grep -qE "ELF|executable"; then
    ensure_tool "linuxdeploy-plugin-qt-x86_64.AppImage" \
        "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage" || \
    ensure_tool "linuxdeploy-plugin-qt-x86_64.AppImage" \
        "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"
fi

ln -sf "${PLUGIN_QT}" "${CACHE_DIR}/linuxdeploy-plugin-qt"
chmod +x "${CACHE_DIR}/linuxdeploy-plugin-qt"
export PATH="${CACHE_DIR}:${PATH}"

# 3. Prepara diretório limpo de plugins Qt
# O Qt empacotado é o do qmake encontrado no PATH: o do sistema na máquina de quem desenvolve, o
# instalado pela ação no GitHub Actions. QMAKE_BIN aponta para outro, se for preciso.
QMAKE_BIN="${QMAKE_BIN:-$(command -v qmake6 || command -v qmake || true)}"
if [ -z "${QMAKE_BIN}" ] || [ ! -x "${QMAKE_BIN}" ]; then
    echo "ERRO: qmake do Qt 6 não encontrado. Instale o Qt 6 ou defina QMAKE_BIN=/caminho/do/qmake."
    exit 1
fi
QT_PLUGINS_DIR="$("${QMAKE_BIN}" -query QT_INSTALL_PLUGINS)"
if [ ! -d "${QT_PLUGINS_DIR}" ]; then
    echo "ERRO: pasta de plugins do Qt não existe: ${QT_PLUGINS_DIR} (informada por ${QMAKE_BIN})."
    exit 1
fi
echo "  Qt: ${QMAKE_BIN} (plugins em ${QT_PLUGINS_DIR})"

CLEAN_PLUGINS="/tmp/draw_clean_qt_plugins"
rm -rf "${CLEAN_PLUGINS}"
mkdir -p "${CLEAN_PLUGINS}"

for d in "${QT_PLUGINS_DIR}"/*; do
    [ -d "$d" ] || continue
    name="$(basename "$d")"
    if [ "$name" = "imageformats" ]; then
        mkdir -p "${CLEAN_PLUGINS}/imageformats"
        cp -P "${QT_PLUGINS_DIR}"/imageformats/libq*.so "${CLEAN_PLUGINS}/imageformats/"
    elif [ "$name" = "platforms" ]; then
        mkdir -p "${CLEAN_PLUGINS}/platforms"
        cp -P "${QT_PLUGINS_DIR}"/platforms/libq*.so "${CLEAN_PLUGINS}/platforms/"
    else
        ln -sf "$d" "${CLEAN_PLUGINS}/$name"
    fi
done

# qmake de fachada: responde como o de verdade, trocando só a pasta de plugins pela limpa.
CUSTOM_QMAKE="/tmp/draw_custom_qmake.sh"
cat << EOF > "${CUSTOM_QMAKE}"
#!/usr/bin/env bash
"${QMAKE_BIN}" "\$@" | sed 's|QT_INSTALL_PLUGINS:${QT_PLUGINS_DIR}|QT_INSTALL_PLUGINS:${CLEAN_PLUGINS}|'
EOF
chmod +x "${CUSTOM_QMAKE}"

export QMAKE="${CUSTOM_QMAKE}"
export NO_STRIP=1
export EXTRA_QT_PLUGINS="platforms,imageformats,iconengines,styles"

# O plugin de TLS do Qt só procura o OpenSSL 3 ao abrir a primeira conexão, então o linuxdeploy não o
# vê como dependência. Sem ele no sistema, atualizações e salas pelo servidor não conectam: vai junto.
OPENSSL_LIBS=()
for lib in libssl.so.3 libcrypto.so.3; do
    path="$(ldconfig -p | awk -v lib="${lib}" '$1 == lib && /x86-64/ && !found { print $NF; found = 1 }')"
    if [ -z "${path}" ]; then
        echo "ERRO: ${lib} não encontrada. Instale o OpenSSL 3 (Ubuntu: libssl3t64; Arch: openssl-3)."
        exit 1
    fi
    OPENSSL_LIBS+=("${path}")
done

# 4. Loop de Construção dos 3 AppImages
for ARCH in "${TARGETS[@]}"; do
    echo ""
    echo "------------------------------------------------------------"
    echo ">> [1/3] Compilando DRAW com arquitetura: ${ARCH}..."
    echo "------------------------------------------------------------"

    BUILD_DIR="${ROOT_DIR}/build/AppImage_${ARCH}"
    APPDIR="/tmp/draw_appdir_${ARCH}"
    FINAL_APPIMAGE="${DIST_DIR}/DRAW-${ARCH}-x86_64.AppImage"

    cmake -B "${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE=Release \
          -DDRAW_ARCH_TARGET="${ARCH}" \
          -DDRAW_BUILD_TESTS=OFF \
          -G Ninja \
          -S "${ROOT_DIR}"

    ninja -C "${BUILD_DIR}" DRAW

    echo ">> [2/3] Estruturando AppDir temporário (${ARCH})..."
    rm -rf "${APPDIR}"
    mkdir -p "${APPDIR}/usr/bin"
    mkdir -p "${APPDIR}/usr/share/applications"
    mkdir -p "${APPDIR}/usr/share/icons/hicolor/512x512/apps"

    cp "${BUILD_DIR}/DRAW" "${APPDIR}/usr/bin/DRAW"
    mkdir -p "${APPDIR}/usr/lib"
    cp -L "${OPENSSL_LIBS[@]}" "${APPDIR}/usr/lib/"
    cp "${ROOT_DIR}/packaging/draw.desktop" "${APPDIR}/usr/share/applications/draw.desktop"
    cp "${ROOT_DIR}/packaging/draw.png" "${APPDIR}/usr/share/icons/hicolor/512x512/apps/draw.png"
    mkdir -p "${APPDIR}/usr/share/licenses/draw"
    cp "${ROOT_DIR}/LICENSE" "${ROOT_DIR}/packaging/THIRD_PARTY_NOTICES.txt" \
       "${ROOT_DIR}/Program/resources/fonts/OFL.txt" "${APPDIR}/usr/share/licenses/draw/"

    # Cria template do script AppRun seguro. Sem LD_LIBRARY_PATH: o linuxdeploy já grava em cada
    # binário onde estão as bibliotecas do pacote, e a variável passaria para o navegador que o DRAW
    # abre, que pegaria o OpenSSL daqui em vez do dele.
    CUSTOM_APPRUN="/tmp/draw_apprun_${ARCH}.sh"
    cat << 'EOF' > "${CUSTOM_APPRUN}"
#!/usr/bin/env bash
HERE="$(dirname "$(readlink -f "$0")")"
export PATH="${HERE}/usr/bin:${PATH}"
export QT_PLUGIN_PATH="${HERE}/usr/plugins:${QT_PLUGIN_PATH:-}"
export QML2_IMPORT_PATH="${HERE}/usr/qml:${QML2_IMPORT_PATH:-}"
export XDG_DATA_DIRS="${HERE}/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"

if [ -f "${HERE}/apprun-hooks/linuxdeploy-plugin-qt-hook.sh" ]; then
    source "${HERE}/apprun-hooks/linuxdeploy-plugin-qt-hook.sh"
fi

exec "${HERE}/usr/bin/DRAW" "$@"
EOF
    chmod +x "${CUSTOM_APPRUN}"

    echo ">> [3/3] Gerando pacote AppImage para ${ARCH}..."
    rm -f "${FINAL_APPIMAGE}"

    TMP_OUT="/tmp/draw_out_${ARCH}"
    rm -rf "${TMP_OUT}"
    mkdir -p "${TMP_OUT}"

    (
        cd "${TMP_OUT}"
        export OUTPUT="DRAW-${ARCH}-x86_64.AppImage"
        "${LINUXDEPLOY}" --appimage-extract-and-run \
                         --appdir "${APPDIR}" \
                         --custom-apprun "${CUSTOM_APPRUN}" \
                         --plugin qt \
                         --output appimage
    )

    GENERATED=$(find "${TMP_OUT}" -maxdepth 1 -name "*.AppImage" | head -n 1)
    if [ -n "${GENERATED}" ]; then
        mv "${GENERATED}" "${FINAL_APPIMAGE}"
        chmod +x "${FINAL_APPIMAGE}"
        echo "  [SUCESSO] Gerado: ${FINAL_APPIMAGE}"
    else
        echo "  [ERRO] Falha ao localizar AppImage gerado em ${TMP_OUT}"
        exit 1
    fi

    rm -rf "${APPDIR}" "${TMP_OUT}"
done

# Limpeza de ferramentas temporárias
rm -rf "${CLEAN_PLUGINS}" "${CUSTOM_QMAKE}"

echo ""
echo "============================================================"
echo "  TODOS OS APPIMAGES FORAM GERADOS COM SUCESSO!"
echo "  AppImages disponíveis em ${DIST_DIR}/:"
ls -lh "${DIST_DIR}"/*.AppImage
echo "============================================================"
