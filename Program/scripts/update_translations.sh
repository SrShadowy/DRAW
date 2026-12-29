#!/usr/bin/env bash
# Atualiza a tradução depois de mudar textos da interface: junta os textos novos em draw_en.ts, gera o
# draw_en.qm que vai dentro do programa e diz quantos faltam traduzir. Gera também o qt_pt.qm (textos
# do próprio Qt em português), cujo .ts é editado à mão. Requer lupdate/lrelease (qt6-tools).
#   update_translations.sh           # junta e gera
#   update_translations.sh --check   # só gera e falha se faltar tradução
set -euo pipefail
cd "$(dirname "$0")/.."

find_tool() {
    for candidate in "${1}6" "/usr/lib/qt6/bin/$1" "$1"; do
        if command -v "$candidate" >/dev/null; then
            echo "$candidate"
            return
        fi
    done
    echo "Não encontrei $1: instale o qt6-tools (Qt Linguist)." >&2
    exit 1
}

ts=resources/i18n/draw_en.ts
qt_ts=resources/i18n/qt_pt.ts
if [ "${1:-}" != "--check" ]; then
    "$(find_tool lupdate)" -silent -locations none -no-obsolete -source-language pt_BR -target-language en \
        -tr-function-alias QT_TRANSLATE_NOOP+=DRAW_UI_TEXT,translate+=TranslateUiText \
        src main.cpp -ts "$ts"
fi
"$(find_tool lrelease)" -silent "$ts" -qm "${ts%.ts}.qm"
"$(find_tool lrelease)" -silent "$qt_ts" -qm "${qt_ts%.ts}.qm"
missing=$(grep -c 'type="unfinished"' "$ts" || true)
echo "Faltam traduzir: $missing"
if [ "${1:-}" = "--check" ] && [ "$missing" -ne 0 ]; then
    exit 1
fi
