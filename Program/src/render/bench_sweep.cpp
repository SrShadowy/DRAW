#include "bench_parts.hpp"
#include "renderer.hpp"
#include "../brush/brush_default_presets.hpp"
#include "../brush/brush_engine.hpp"
#include "../brush/brush_param_catalog.hpp"
#include "../core/base/logger.hpp"
#include "../core/canvas/canvas.hpp"
#include <chrono>

namespace Draw::BenchParts {

BrushParams PresetParams(const std::string& id) {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& preset : presets) {
        if (preset.id == id) {
            return preset.params;
        }
    }
    return BrushParams{};
}

// Traço rápido de ponta a ponta com um pincel de fábrica no tamanho máximo: poucos eventos da caneta,
// cada um com muitos carimbos. É o caso que trava a tela (cada evento só volta quando todos os
// carimbos dele terminam). Folha pintada por inteiro, como um quadro em andamento.
int RunSweepBench(const std::string& preset_id, int width, int height, const std::string& name) {
    constexpr int kEvents = 8;
    constexpr double kEventMs = 8;
    constexpr int kPressurePercent = 80;   // caneta firme, sem chegar ao fundo
    constexpr int kFullPercent = 100;
    constexpr double kPressure = static_cast<double>(kPressurePercent) / kFullPercent;
    Logger::Instance().SetLogLevel(LogLevel::Warning);
    Canvas canvas(width, height);
    for (int ty = 0; ty * Tile::SIZE < height; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < width; ++tx) {
            Tile* tile = canvas.ActiveLayer()->Grid().GetOrCreateTile(tx, ty);
            std::fill_n(tile->Data(), Tile::PIXEL_COUNT,
                        Color32(static_cast<uint8_t>(40 + tx * 9), static_cast<uint8_t>(90 + ty * 7), 170, 255));
        }
    }
    BrushParams params = PresetParams(preset_id);
    params.size = kMaxBrushSizePx;
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(Color32(230, 40, 40, 255));

    std::vector<uint8_t> comp_buf(static_cast<size_t>(width) * height * 4, 0);
    TileSurface composite_surf{comp_buf.data(), width * 4, width, height, true};
    Renderer renderer;
    std::vector<double> dab_times;
    std::vector<double> comp_times;
    for (int i = 0; i <= kEvents; ++i) {
        const double t = static_cast<double>(i) / kEvents;
        const StrokePoint pt(Vec2(width * t, height * t), kPressure, 0, 0, i * kEventMs);
        const auto t0 = std::chrono::high_resolution_clock::now();
        if (i == 0) {
            engine.BeginStroke(canvas, pt);
        } else {
            engine.UpdateStroke(canvas, pt);
        }
        const auto t1 = std::chrono::high_resolution_clock::now();
        renderer.CompositeTiles(canvas, composite_surf, engine.LastDirtyTiles());
        const auto t2 = std::chrono::high_resolution_clock::now();
        dab_times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        comp_times.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
    }
    engine.EndStroke(canvas);
    std::cout << "Dabs: " << engine.StrokeDabCount() << "\n";
    Stats dab_stats = ComputeStats(dab_times);
    Stats comp_stats = ComputeStats(comp_times);
    PrintTable(name, dab_stats, comp_stats);
    return 0;
}

} // namespace Draw::BenchParts
