#pragma once

// Cena dos testes do traço pesado: folha 3840×2160 pintada por inteiro numa janela 1280×720 e um
// risco em ziguezague de ponta a ponta (a mesma folha do `--bench sweep_oil_real`).
#include "../src/brush/brush_default_presets.hpp"
#include "../src/core/canvas/canvas.hpp"

#include <QPointF>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace DrawTest::HeavyStroke {

using Clock = std::chrono::steady_clock;

inline constexpr int kSheetW = 3840;
inline constexpr int kSheetH = 2160;
inline constexpr int kWidgetW = 1280;
inline constexpr int kWidgetH = 720;
inline constexpr float kFitZoom = 0.3f;   // a folha inteira cabe na janela
inline constexpr const char* kOilRealId = "builtin_oil_pigment";

inline double MsBetween(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

// Parâmetros do pincel de fábrica `id`.
inline Draw::BrushParams PresetParams(const std::string& id) {
    std::vector<Draw::BrushPreset> presets;
    Draw::AppendDefaultBrushPresets(presets);
    for (const Draw::BrushPreset& preset : presets) {
        if (preset.id == id) {
            return preset.params;
        }
    }
    assert(false && "preset padrão não encontrado");
    return Draw::BrushParams{};
}

// O pincel de fábrica `id` no tamanho `size_px`.
inline Draw::BrushParams PresetAt(const std::string& id, double size_px) {
    Draw::BrushParams params = PresetParams(id);
    params.size = size_px;
    return params;
}

// Folha pintada por inteiro, como um quadro em andamento.
inline std::shared_ptr<Draw::Canvas> MakePaintedSheet() {
    using namespace Draw;
    constexpr int kRedBase = 40;
    constexpr int kRedStep = 9;
    constexpr int kGreenBase = 90;
    constexpr int kGreenStep = 7;
    constexpr uint8_t kBlue = 170;
    auto canvas = std::make_shared<Canvas>(kSheetW, kSheetH, 300.0);
    Layer* layer = canvas->ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < kSheetH; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheetW; ++tx) {
            Tile* tile = layer->Grid().GetOrCreateTile(tx, ty);
            std::fill_n(tile->Data(), Tile::PIXEL_COUNT,
                        Color32(static_cast<uint8_t>(kRedBase + tx * kRedStep),
                                static_cast<uint8_t>(kGreenBase + ty * kGreenStep), kBlue, 255));
        }
    }
    layer->BumpRevision();
    return canvas;
}

// Ponto `t` (0..1) de um risco em ziguezague que atravessa a folha `sweeps` vezes, em pixels de tela.
inline QPointF SweepPoint(double t, int sweeps) {
    const double sheet_w = kSheetW * static_cast<double>(kFitZoom);
    const double sheet_h = kSheetH * static_cast<double>(kFitZoom);
    const double left = (kWidgetW - sheet_w) * 0.5;
    const double top = (kWidgetH - sheet_h) * 0.5;
    const double along = t * sweeps;
    const int lap = std::min(sweeps - 1, static_cast<int>(along));
    const double in_lap = along - lap;
    const double x = (lap % 2 == 0) ? in_lap : 1.0 - in_lap;
    return QPointF(left + sheet_w * x, top + sheet_h * t);
}

} // namespace DrawTest::HeavyStroke
