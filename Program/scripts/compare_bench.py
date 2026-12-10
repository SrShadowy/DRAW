#!/usr/bin/env python3
"""
compare_bench.py — Script de Comparação de Benchmarks e Detecção de Gargalos (F4b)

Compara duas execuções de benchmark (antes/depois ou dois cenários) do DRAW Studio
e produz uma tabela comparativa em Markdown com p50, p95, p99 e percentuais de variação.
Responde automaticamente à pergunta: 'O gargalo é Dab ou Composite?'.

Uso:
  # Executar e comparar diretamente usando o binário:
  python3 Program/scripts/compare_bench.py --run small
  python3 Program/scripts/compare_bench.py --run large

  # Comparar dois arquivos de saída salvos:
  python3 Program/scripts/compare_bench.py baseline.txt current.txt
"""

import sys
import os
import re
import argparse
import subprocess
from typing import Dict, Optional, Tuple

class BenchRecord:
    def __init__(self, phase: str, count: int, total_ms: float, mean_ms: float, p50_ms: float, p95_ms: float, p99_ms: float):
        self.phase = phase
        self.count = count
        self.total_ms = total_ms
        self.mean_ms = mean_ms
        self.p50_ms = p50_ms
        self.p95_ms = p95_ms
        self.p99_ms = p99_ms

def parse_bench_output(text: str) -> Dict[str, BenchRecord]:
    """Extrai os dados da tabela de benchmark a partir da saída padrão."""
    pattern = re.compile(
        r"^(Dab \(Brush\)|Composite)\s+(\d+)\s+([\d\.]+)\s+([\d\.]+)\s+([\d\.]+)\s+([\d\.]+)\s+([\d\.]+)",
        re.MULTILINE
    )
    records = {}
    for match in pattern.finditer(text):
        phase = match.group(1).strip()
        record = BenchRecord(
            phase=phase,
            count=int(match.group(2)),
            total_ms=float(match.group(3)),
            mean_ms=float(match.group(4)),
            p50_ms=float(match.group(5)),
            p95_ms=float(match.group(6)),
            p99_ms=float(match.group(7))
        )
        records[phase] = record
    return records

def run_bench(binary_path: str, scenario: str) -> Tuple[str, Dict[str, BenchRecord]]:
    """Executa o DRAW no modo benchmark headless e captura a saída."""
    if not os.path.exists(binary_path):
        raise FileNotFoundError(f"Binário não encontrado: {binary_path}")

    cmd = [binary_path, "--bench", scenario]
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=True)
    records = parse_bench_output(result.stdout)
    return result.stdout, records

def analyze_bottleneck(records: Dict[str, BenchRecord]) -> str:
    """Responde se o gargalo dominante do traço é Dab ou Composite."""
    dab = records.get("Dab (Brush)")
    comp = records.get("Composite")

    if not dab and not comp:
        return "Indeterminado (sem dados suficientes)"
    if not dab:
        return "Composite"
    if not comp:
        return "Dab (Brush)"

    # Se composite leva significativamente mais tempo no total ou p95
    if comp.total_ms > dab.total_ms * 1.5 or comp.p95_ms > dab.p95_ms * 1.5:
        return f"Composite (consome {comp.total_ms / max(0.001, dab.total_ms):.1f}x mais tempo total que Dab)"
    elif dab.total_ms > comp.total_ms * 1.5 or dab.p95_ms > comp.p95_ms * 1.5:
        return f"Dab/Pincel (consome {dab.total_ms / max(0.001, comp.total_ms):.1f}x mais tempo total que Composite)"
    else:
        return f"Equilibrado (Dab: {dab.total_ms:.1f}ms vs Comp: {comp.total_ms:.1f}ms)"

def format_diff(before_val: float, after_val: float) -> str:
    diff = after_val - before_val
    if before_val <= 0.0001:
        pct = 0.0
    else:
        pct = (diff / before_val) * 100.0

    sign = "+" if diff > 0 else ""
    if pct <= -5.0:
        tag = "⚡ MELHORA"
    elif pct >= 5.0:
        tag = "⚠️ REGRESSÃO"
    else:
        tag = "≈ ESTÁVEL"
    return f"{sign}{diff:.2f} ms ({sign}{pct:.1f}%) {tag}"

def generate_comparison_table(before: Dict[str, BenchRecord], after: Dict[str, BenchRecord], title_before="Antes", title_after="Depois") -> str:
    lines = []
    lines.append(f"### Comparação de Desempenho: {title_before} vs {title_after}\n")
    lines.append("| Fase | Métrica | " + title_before + " | " + title_after + " | Diferença / Impacto |")
    lines.append("| :--- | :--- | :---: | :---: | :--- |")

    phases = ["Dab (Brush)", "Composite"]
    for p in phases:
        b = before.get(p)
        a = after.get(p)
        if not b or not a:
            continue

        lines.append(f"| **{p}** | Total | {b.total_ms:.2f} ms | {a.total_ms:.2f} ms | {format_diff(b.total_ms, a.total_ms)} |")
        lines.append(f"| | Média | {b.mean_ms:.2f} ms | {a.mean_ms:.2f} ms | {format_diff(b.mean_ms, a.mean_ms)} |")
        lines.append(f"| | p50 | {b.p50_ms:.2f} ms | {a.p50_ms:.2f} ms | {format_diff(b.p50_ms, a.p50_ms)} |")
        lines.append(f"| | p95 | {b.p95_ms:.2f} ms | {a.p95_ms:.2f} ms | {format_diff(b.p95_ms, a.p95_ms)} |")
        lines.append(f"| | p99 | {b.p99_ms:.2f} ms | {a.p99_ms:.2f} ms | {format_diff(b.p99_ms, a.p99_ms)} |")

    lines.append("\n**Diagnóstico de Gargalos:**")
    lines.append(f"- **{title_before}**: {analyze_bottleneck(before)}")
    lines.append(f"- **{title_after}**: {analyze_bottleneck(after)}")
    return "\n".join(lines)

def main():
    parser = argparse.ArgumentParser(description="Compara execuções de benchmark do DRAW Studio (F4b).")
    parser.add_argument("--bin", default="build/Desktop_Debug/DRAW", help="Caminho do binário DRAW")
    parser.add_argument("--run", choices=["small", "large", "huge", "opacity"], help="Executa um cenário de benchmark e exibe análise")
    parser.add_argument("files", nargs="*", help="Dois arquivos de log de benchmark para comparação")

    args = parser.parse_args()

    if args.run:
        print(f"Executando cenário '{args.run}' com {args.bin}...")
        raw_output, records = run_bench(args.bin, args.run)
        print(raw_output)
        print("\n=======================================================")
        print(f" DIAGNÓSTICO: Gargalo no cenário '{args.run}'")
        print("=======================================================")
        print(analyze_bottleneck(records))
        print("=======================================================\n")
        return 0

    if len(args.files) == 2:
        file_before, file_after = args.files
        with open(file_before, "r", encoding="utf-8") as f:
            rec_before = parse_bench_output(f.read())
        with open(file_after, "r", encoding="utf-8") as f:
            rec_after = parse_bench_output(f.read())

        table = generate_comparison_table(rec_before, rec_after, file_before, file_after)
        print(table)
        return 0

    parser.print_help()
    return 1

if __name__ == "__main__":
    sys.exit(main())
