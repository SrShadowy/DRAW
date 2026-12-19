#!/usr/bin/env python3
"""Compara duas gravações de canvas em RGBA cru e mede o tamanho da diferença.

Serve para auditar mudanças que podem mexer em pixels (quantização, resolução menor de absorção,
SIMD com outra ordem de contas): o hash só diz "mudou", este script diz *quanto*. As gravações saem
do próprio programa:

    ./build/Desktop_Release/DRAW --bench sweep_oil_real_mid --dump-canvas /tmp/a.raw
    ./build/Desktop_Release_Q16/DRAW --bench sweep_oil_real_mid --dump-canvas /tmp/b.raw
    Program/scripts/compare_canvas.py /tmp/a.raw /tmp/b.raw --width 3840 --height 2160

Saída: bytes (canais) diferentes, pixels diferentes, delta máximo por canal, histograma dos deltas e
a caixa dos pixels que mudaram. Código de saída 1 quando há qualquer diferença.
"""

import argparse
import sys

import numpy as np

CHANNELS = ("R", "G", "B", "A")


def main() -> int:
    parser = argparse.ArgumentParser(description="Compara dois canvases RGBA crus.")
    parser.add_argument("a", help="gravação de referência")
    parser.add_argument("b", help="gravação a comparar")
    parser.add_argument("--width", type=int, default=3840)
    parser.add_argument("--height", type=int, default=2160)
    args = parser.parse_args()

    expected = args.width * args.height * 4
    a = np.fromfile(args.a, dtype=np.uint8)
    b = np.fromfile(args.b, dtype=np.uint8)
    for path, data in ((args.a, a), (args.b, b)):
        if data.size != expected:
            print(f"{path}: {data.size} bytes, esperado {expected} "
                  f"({args.width}x{args.height}x4)", file=sys.stderr)
            return 2

    delta = np.abs(a.astype(np.int16) - b.astype(np.int16))
    changed = delta > 0
    changed_channels = int(changed.sum())
    changed_pixels = int(changed.reshape(-1, 4).any(axis=1).sum())
    total_pixels = args.width * args.height
    total_channels = total_pixels * 4

    print(f"canvas:      {args.width}x{args.height} ({total_pixels} pixels)")
    print(f"canais:      {changed_channels} de {total_channels} diferentes "
          f"({100.0 * changed_channels / total_channels:.4f}%)")
    print(f"pixels:      {changed_pixels} de {total_pixels} diferentes "
          f"({100.0 * changed_pixels / total_pixels:.4f}%)")

    if changed_channels == 0:
        print("resultado:   IDÊNTICO byte a byte")
        return 0

    print(f"delta máx:   {int(delta.max())}")
    for index, name in enumerate(CHANNELS):
        channel = delta.reshape(-1, 4)[:, index]
        print(f"  canal {name}: máx {int(channel.max())}, "
              f"{int((channel > 0).sum())} valores diferentes")

    histogram = np.bincount(delta[changed], minlength=256)
    parts = [f"{value}x{deltas}" for value, deltas in enumerate(histogram) if deltas]
    print(f"histograma:  {' '.join(parts)}")

    ys, xs = np.nonzero(changed.reshape(args.height, args.width, 4).any(axis=2))
    print(f"caixa:       x {int(xs.min())}..{int(xs.max())}, y {int(ys.min())}..{int(ys.max())}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
