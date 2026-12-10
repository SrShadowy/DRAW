#!/usr/bin/env bash
set -e
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd)"
BIN="$DIR/build/Desktop_Debug/DRAW"

if [ ! -f "$BIN" ]; then
    echo "Compilando DRAW..."
    cmake -B "$DIR/build/Desktop_Debug" -G Ninja -S "$DIR"
    ninja -C "$DIR/build/Desktop_Debug"
fi

exec "$BIN" "$@"
