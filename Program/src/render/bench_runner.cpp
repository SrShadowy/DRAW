#include "bench_runner.hpp"
#include "renderer.hpp"
#include "../core/canvas/canvas.hpp"
#include "../brush/brush_engine.hpp"
#include "../brush/brush_default_presets.hpp"
#include "../core/base/logger.hpp"
#include <iostream>
#include <vector>
#include <chrono>
#include <algorithm>
#include <iomanip>
#include <numeric>
#include <cmath>
#include <string>

namespace Draw {

namespace {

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

Stats ComputeStats(std::vector<double>& samples) {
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

void PrintTable(const std::string& title, const Stats& dab_stats, const Stats& comp_stats) {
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

int RunStrokeBench(int width, int height, int num_layers, int stroke_points, const std::string& name,
                   double brush_size = 60.0, BrushPaintMode mode = BrushPaintMode::Color,
                   ColorMixMode mix_mode = ColorMixMode::Regular, double smudge_paint = 0.0,
                   double span_px = 0.0, bool carry_ink = false, int bristle_count = 0) {
    Canvas canvas(width, height);
    for (int l = 1; l < num_layers; ++l) {
        canvas.AddLayer("Camada " + std::to_string(l + 1), LayerType::Raster);
    }

    // Pré-preenche tiles para simular camadas reais pintadas (~30% de densidade)
    for (size_t l = 0; l < canvas.LayerCount(); ++l) {
        auto layer = canvas.GetLayer(l);
        if (!layer) {
            continue;
        }
        for (int ty = 0; ty < (height / Tile::SIZE); ty += 2) {
            for (int tx = 0; tx < (width / Tile::SIZE); tx += 2) {
                Tile* t = layer->Grid().GetOrCreateTile(tx, ty);
                if (t) {
                    std::fill_n(t->Data(), Tile::PIXEL_COUNT, Color32(static_cast<uint8_t>(l * 20), 100, 150, 180));
                }
            }
        }
    }

    BrushEngine engine;
    if (span_px > 0.0) {
        engine.SetStabilizerLevel(0);
    }
    BrushParams params;
    params.mode = mode;
    params.mix_mode = mix_mode;
    params.smudge_paint = smudge_paint;
    params.size = brush_size;
    params.carry_ink = carry_ink;
    // F21g: o pincel de cerdas carrega tinta por cerda (o patch do F21f é dispensado nesse caminho).
    params.bristle_count = bristle_count;
    if (bristle_count > 0) {
        params.carry_ink = true;
        params.bristle_spread = 0.9;
        params.bristle_width = 0.22;
        params.bristle_tilt = 0.6;
    }
    engine.SetParams(params);
    engine.SetActiveColor(Color32(230, 40, 40, 255));

    std::vector<uint8_t> comp_buf(static_cast<size_t>(width) * height * 4, 0);
    TileSurface composite_surf{comp_buf.data(), width * 4, width, height, true};
    Renderer renderer;

    std::vector<double> dab_times;
    std::vector<double> comp_times;
    dab_times.reserve(stroke_points);
    comp_times.reserve(stroke_points);

    const double move = (span_px > 0.0) ? span_px : (width - 200.0);
    const double start_x = (span_px > 0.0) ? (width * 0.5 - move * 0.5) : 100.0;
    const double start_y = (span_px > 0.0) ? (height * 0.5) : 100.0;

    for (int i = 0; i < stroke_points; ++i) {
        double t = static_cast<double>(i) / static_cast<double>(stroke_points);
        double x = start_x + move * t;
        double y = start_y + ((span_px > 0.0) ? 0.0 : ((height - 200.0) * t + 50.0 * std::sin(t * 6.28)));
        StrokePoint pt(Vec2(x, y), 0.5 + 0.5 * std::sin(t * 3.14), 0.0, 0.0, t * 1000.0);

        auto t0 = std::chrono::high_resolution_clock::now();
        if (i == 0) {
            engine.BeginStroke(canvas, pt);
        } else {
            engine.UpdateStroke(canvas, pt);
        }
        auto t1 = std::chrono::high_resolution_clock::now();
        dab_times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());

        auto t2 = std::chrono::high_resolution_clock::now();
        renderer.CompositeTiles(canvas, composite_surf, engine.LastDirtyTiles());
        auto t3 = std::chrono::high_resolution_clock::now();
        comp_times.push_back(std::chrono::duration<double, std::milli>(t3 - t2).count());

    }
    engine.EndStroke(canvas);
    Draw::Logger::Instance().Flush();
    std::cout << "Dabs: " << engine.StrokeDabCount() << "\n";

    Stats dab_stats = ComputeStats(dab_times);
    Stats comp_stats = ComputeStats(comp_times);
    PrintTable(name, dab_stats, comp_stats);
    return 0;
}

int RunOpacityBench() {
    constexpr int w = 2000;
    constexpr int h = 2000;
    constexpr int num_layers = 12;
    constexpr int iterations = 20;

    Canvas canvas(w, h);
    for (int l = 1; l < num_layers; ++l) {
        canvas.AddLayer("Camada " + std::to_string(l + 1), LayerType::Raster);
    }

    // Preenche camadas com dados
    for (size_t l = 0; l < canvas.LayerCount(); ++l) {
        auto layer = canvas.GetLayer(l);
        if (!layer) {
            continue;
        }
        for (int ty = 0; ty < (h / Tile::SIZE); ty += 2) {
            for (int tx = 0; tx < (w / Tile::SIZE); tx += 2) {
                Tile* t = layer->Grid().GetOrCreateTile(tx, ty);
                if (t) {
                    std::fill_n(t->Data(), Tile::PIXEL_COUNT, Color32(static_cast<uint8_t>(l * 20), 80, 120, 200));
                }
            }
        }
    }

    std::vector<uint8_t> comp_buf(static_cast<size_t>(w) * h * 4, 0);
    TileSurface composite_surf{comp_buf.data(), w * 4, w, h, true};
    Renderer renderer;
    renderer.CompositeRect(canvas, composite_surf, RectI(0, 0, w, h));

    auto top_layer = canvas.GetLayer(num_layers - 1);
    std::vector<double> comp_times;
    comp_times.reserve(iterations);

    for (int i = 0; i < iterations; ++i) {
        float op = static_cast<float>(i % 100) / 100.0f;
        top_layer->SetOpacity(op);

        auto t0 = std::chrono::high_resolution_clock::now();
        renderer.CompositeRect(canvas, composite_surf, RectI(0, 0, w, h));
        auto t1 = std::chrono::high_resolution_clock::now();
        comp_times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }

    Stats comp_stats = ComputeStats(comp_times);
    Stats dab_dummy;
    PrintTable("Opacidade (1 camada modificada em 12 camadas, 4000x4000)", dab_dummy, comp_stats);
    return 0;
}

// F21f — custo por carimbo do pincel que carrega tinta (patch) contra o carimbo plano, nas três
// larguras do roadmap. Um evento avança mais que o spacing para cada dab aparecer no lote.
int RunCarryInkBench() {
    constexpr int kSizes[] = {64, 200, 600};
    constexpr int kPoints = 40;
    constexpr int kSpanPerDiameter = 8;
    constexpr int kMargin = 400;
    // O log de fim de traço polui a tabela do benchmark; o número de dabs é impresso à parte.
    Logger::Instance().SetLogLevel(LogLevel::Warning);
    for (int size : kSizes) {
        const int span = size * kSpanPerDiameter;
        const int w = span + kMargin;
        const int h = size * 2 + 200;
        for (bool carry : {false, true}) {
            const std::string name = "Carry ink " + std::to_string(size) + "px " +
                                     (carry ? "on" : "off");
            RunStrokeBench(w, h, 1, kPoints, name, static_cast<double>(size), BrushPaintMode::Color,
                           ColorMixMode::Regular, 0.0, span, carry);
        }
    }
    return 0;
}

// F21g — custo por carimbo das cerdas contra o carimbo único, nas três larguras do roadmap.
int RunBristleBench() {
    constexpr int kSizes[] = {64, 200, 600};
    constexpr int kPoints = 40;
    constexpr int kSpanPerDiameter = 8;
    constexpr int kMargin = 400;
    constexpr int kBristles = 12;
    Logger::Instance().SetLogLevel(LogLevel::Warning);
    for (int size : kSizes) {
        const int span = size * kSpanPerDiameter;
        const int w = span + kMargin;
        const int h = size * 2 + 200;
        for (int count : {0, kBristles}) {
            const std::string name = "Bristles " + std::to_string(size) + "px " +
                                     (count > 0 ? "on" : "off");
            RunStrokeBench(w, h, 1, kPoints, name, static_cast<double>(size), BrushPaintMode::Color,
                           ColorMixMode::Regular, 0.0, span, false, count);
        }
    }
    return 0;
}

} // namespace

int BenchRunner::Run(const std::string& scenario) {
    if (scenario == "small") {
        return RunStrokeBench(1920, 1080, 4, 60, "Cenário SMALL (1920x1080, 4 camadas, 60 dabs)");
    } else if (scenario == "large") {
        return RunStrokeBench(8000, 8000, 12, 100, "Cenário LARGE (8000x8000, 12 camadas, 100 dabs)");
    } else if (scenario == "huge") {
        return RunStrokeBench(8000, 8000, 12, 10, "Cenário HUGE (8000x8000, 12 camadas, brush 5000px, 10 dabs)", 5000.0);
    } else if (scenario == "smudge") {
        return RunStrokeBench(8000, 8000, 1, 5, "Cenário SMUDGE (8000x8000, brush 5000px, 40px move)",
                              5000.0, BrushPaintMode::Smudge, ColorMixMode::Regular, 0.0, 40.0);
    } else if (scenario == "smudge_pigment") {
        return RunStrokeBench(8000, 8000, 1, 5, "Cenário SMUDGE PIGMENT (8000x8000, brush 5000px, 40px move)",
                              5000.0, BrushPaintMode::Smudge, ColorMixMode::Pigment, 0.3, 40.0);
    } else if (scenario == "carry_ink") {
        return RunCarryInkBench();
    } else if (scenario == "bristles") {
        return RunBristleBench();
    } else if (scenario == "oil_real" || scenario == "oil_real_large") {
        const bool large = (scenario == "oil_real_large");
        std::vector<BrushPreset> presets;
        AppendDefaultBrushPresets(presets);
        BrushParams oil_params;
        for (const auto& p : presets) {
            if (p.id == "builtin_oil_pigment") {
                oil_params = p.params;
                break;
            }
        }
        Canvas canvas(4000, 4000);
        for (int ty = 0; ty < (4000 / Tile::SIZE); ty += 2) {
            for (int tx = 0; tx < (4000 / Tile::SIZE); tx += 2) {
                if (Tile* t = canvas.ActiveLayer()->Grid().GetOrCreateTile(tx, ty)) {
                    std::fill_n(t->Data(), Tile::PIXEL_COUNT, Color32(40, 100, 180, 220));
                }
            }
        }
        oil_params.size = large ? 400.0 : 48.0;
        BrushEngine engine;
        engine.SetStabilizerLevel(0);
        engine.SetParams(oil_params);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        std::vector<double> dab_times;
        constexpr int kSteps = 30;
        for (int i = 0; i < kSteps; ++i) {
            const double x = 500.0 + i * 20.0;
            const double y = 500.0 + std::sin(i * 0.3) * 40.0;
            StrokePoint pt(Vec2(x, y), 0.8, 0.0, 0.0, i * 8.0);
            auto t0 = std::chrono::high_resolution_clock::now();
            if (i == 0) engine.BeginStroke(canvas, pt);
            else engine.UpdateStroke(canvas, pt);
            auto t1 = std::chrono::high_resolution_clock::now();
            dab_times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        engine.EndStroke(canvas);
        Stats dab_stats = ComputeStats(dab_times);
        Stats comp_dummy;
        PrintTable(large ? "Cenário ÓLEO REAL LARGE (4000x4000, 400px, 30 eventos x 20px)"
                         : "Cenário ÓLEO REAL (4000x4000, 48px, 30 eventos x 20px)",
                   dab_stats, comp_dummy);
        return 0;
    } else if (scenario == "opacity") {
        return RunOpacityBench();
    } else {
        std::cerr << "Cenário desconhecido: " << scenario
                  << " (opções: small, large, huge, smudge, smudge_pigment, carry_ink, bristles,"
                     " oil_real, oil_real_large, opacity)" << std::endl;
        return 1;
    }
}

} // namespace Draw
