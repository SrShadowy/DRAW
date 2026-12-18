#pragma once

// Peças comuns dos cenários do --bench: a tabela de tempos e os cenários que moram em arquivo próprio.
#include "../brush/brush_params.hpp"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

namespace Draw::BenchParts {

struct Stats {
    double min_ms = 0.0;
    double max_ms = 0.0;
    double mean_ms = 0.0;
    double p50_ms = 0.0;
    double p95_ms = 0.0;
    double p99_ms = 0.0;
    double total_ms = 0.0;
    size_t count = 0;
};

inline Stats ComputeStats(std::vector<double>& samples) {
    Stats s;
    if (samples.empty()) {
        return s;
    }
    s.count = samples.size();
    std::sort(samples.begin(), samples.end());
    s.min_ms = samples.front();
    s.max_ms = samples.back();
    s.total_ms = std::accumulate(samples.begin(), samples.end(), 0.0);
    s.mean_ms = s.total_ms / s.count;
    s.p50_ms = samples[static_cast<size_t>(s.count * 0.50)];
    s.p95_ms = samples[static_cast<size_t>(s.count * 0.95)];
    s.p99_ms = samples[static_cast<size_t>(std::min(s.count - 1, static_cast<size_t>(s.count * 0.99)))];
    return s;
}

inline void PrintTable(const std::string& title, const Stats& dab_stats, const Stats& comp_stats) {
    std::cout << "\n========================================================================\n";
    std::cout << " BENCHMARK: " << title << "\n";
    std::cout << "========================================================================\n";
    std::cout << std::left << std::setw(14) << "Fase"
              << std::right << std::setw(10) << "Amostras"
              << std::setw(10) << "Total(ms)"
              << std::setw(9) << "Méd(ms)"
              << std::setw(9) << "p50(ms)"
              << std::setw(9) << "p95(ms)"
              << std::setw(9) << "p99(ms)"
              << "\n------------------------------------------------------------------------\n";

    if (dab_stats.count > 0) {
        std::cout << std::left << std::setw(14) << "Dab (Brush)"
                  << std::right << std::setw(10) << dab_stats.count
                  << std::fixed << std::setprecision(2)
                  << std::setw(10) << dab_stats.total_ms
                  << std::setw(9) << dab_stats.mean_ms
                  << std::setw(9) << dab_stats.p50_ms
                  << std::setw(9) << dab_stats.p95_ms
                  << std::setw(9) << dab_stats.p99_ms
                  << "\n";
    }

    if (comp_stats.count > 0) {
        std::cout << std::left << std::setw(14) << "Composite"
                  << std::right << std::setw(10) << comp_stats.count
                  << std::fixed << std::setprecision(2)
                  << std::setw(10) << comp_stats.total_ms
                  << std::setw(9) << comp_stats.mean_ms
                  << std::setw(9) << comp_stats.p50_ms
                  << std::setw(9) << comp_stats.p95_ms
                  << std::setw(9) << comp_stats.p99_ms
                  << "\n";
    }
    std::cout << "========================================================================\n" << std::endl;
}

// Parâmetros de um pincel de fábrica pelo id (padrão do motor se não existir).
[[nodiscard]] BrushParams PresetParams(const std::string& id);

// Traço rápido de ponta a ponta com o pincel de fábrica `preset_id` no tamanho máximo.
int RunSweepBench(const std::string& preset_id, int width, int height, const std::string& name);

} // namespace Draw::BenchParts
