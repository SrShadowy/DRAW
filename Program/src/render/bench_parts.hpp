#pragma once

// Peças comuns dos cenários do --bench: a tabela de tempos e os cenários que moram em arquivo próprio.
#include "../brush/brush_param_catalog.hpp"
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

// Eventos da caneta do traço rápido de ponta a ponta: poucos, cada um com muitos carimbos.
inline constexpr int kSweepEvents = 8;
// O caso médio do uso real (registros de 2026-12-18): pincel de 600 px, eventos de uma caneta
// em movimento contínuo, centenas de carimbos por traço.
inline constexpr double kSweepMidBrushPx = 600.0;
inline constexpr int kSweepMidEvents = 60;
// Fundo do cenário rápido. Hoje ele era chapado (uma cor por ladrilho), o que fazia o cache de
// codificação do dedo acertar quase 100% e sumir do número o custo de recodificar. Dois níveis de
// textura medem o outro lado: pintura lisa (paleta local pequena) e foto granulada (cor quase única
// por pixel). 0 = chapado, como era antes.
inline constexpr double kUnderFlatNoise = 0.0;
inline constexpr double kUnderSmoothNoise = 3.0;
inline constexpr double kUnderGranularNoise = 90.0;

// Traço rápido de ponta a ponta com o pincel de fábrica `preset_id` em `size_px` (de fábrica, o
// tamanho máximo), entregue em `events` eventos da caneta.
int RunSweepBench(const std::string& preset_id, int width, int height, const std::string& name,
                  double size_px = kMaxBrushSizePx, int events = kSweepEvents,
                  double texture_noise = kUnderFlatNoise, const std::string& dump_canvas_path = {});

} // namespace Draw::BenchParts
