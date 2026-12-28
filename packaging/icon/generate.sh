#!/usr/bin/env bash
# Gera, a partir do draw.svg desta pasta, todos os ícones do programa e do site.
# Precisa de rsvg-convert (librsvg) e magick (ImageMagick 7).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${HERE}/../.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

render() { rsvg-convert -w "$1" -h "$1" "${HERE}/draw.svg" -o "$2"; }

render 512 "${ROOT}/packaging/draw.png"

ICO=()
for size in 256 128 64 48 32 24 16; do render "${size}" "${WORK}/${size}.png"; ICO+=("${WORK}/${size}.png"); done
magick "${ICO[@]}" "${ROOT}/Program/resources/windows/draw.ico"

cp "${HERE}/draw.svg" "${ROOT}/docs/favicon.svg"
render 32 "${ROOT}/docs/favicon.png"
# A Apple pinta de preto o que for transparente: fundo da cor do site.
rsvg-convert -w 180 -h 180 -b '#17161a' "${HERE}/draw.svg" -o "${ROOT}/docs/favicon-180.png"
