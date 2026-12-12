#include "brush_builtin_tips.hpp"
#include "brush_texture_generators.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Draw {

namespace {

constexpr int kMaxValue = 255;

// Ponta de cerdas: pontos macios sorteados dentro de um círculo.
constexpr int kBristleSide = 128;
constexpr int kBristleCount = 300;
constexpr double kBristleMinRadius = 2.5;
constexpr double kBristleRadiusRange = 4.5;
constexpr double kBristleMinInk = 0.65;
constexpr uint32_t kBristleSeed = 0x5A17u;

// Tela de pintura: trama de fios + grão, repetível (o lado é múltiplo do período e do grão).
constexpr int kCanvasSide = 256;
constexpr int kThreadPeriod = 8;
constexpr int kGrainCell = 4;
constexpr int kClumpCell = 16;   // manchas maiores que quebram a regularidade da trama
constexpr double kClumpDepth = 0.2;
constexpr double kWeaveDepth = 0.16;
constexpr double kGrainDepth = 0.34;
constexpr uint32_t kGrainSeed = 0xC0A7u;
constexpr double kPi = 3.141592653589793;

double Hash01(uint32_t x, uint32_t y, uint32_t seed) noexcept {
    uint32_t h = x * 0x1f1f1f1fu ^ y * 0x9e3779b9u ^ seed * 0x85ebca6bu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return static_cast<double>(h & 0xFFFFu) / 65536.0;
}

BrushTipPtr MakeBristleTip() {
    std::vector<uint8_t> mask(static_cast<size_t>(kBristleSide) * kBristleSide, 0);
    const double center = (kBristleSide - 1) * 0.5;
    for (int i = 0; i < kBristleCount; ++i) {
        const double angle = Hash01(i, 0, kBristleSeed) * 2.0 * kPi;
        const double radius = kBristleMinRadius + Hash01(i, 1, kBristleSeed) * kBristleRadiusRange;
        const double reach = std::sqrt(Hash01(i, 2, kBristleSeed)) * (center - radius);
        const double ink = kBristleMinInk + Hash01(i, 3, kBristleSeed) * (1.0 - kBristleMinInk);
        const double cx = center + std::cos(angle) * reach;
        const double cy = center + std::sin(angle) * reach;
        for (int y = static_cast<int>(cy - radius); y <= static_cast<int>(cy + radius) + 1; ++y) {
            for (int x = static_cast<int>(cx - radius); x <= static_cast<int>(cx + radius) + 1; ++x) {
                if (x < 0 || y < 0 || x >= kBristleSide || y >= kBristleSide) {
                    continue;
                }
                const double d = std::hypot(x - cx, y - cy) / radius;
                const auto value = static_cast<uint8_t>(std::clamp((1.0 - d) * 2.0, 0.0, 1.0) * ink * 255.0);
                uint8_t& cell = mask[static_cast<size_t>(y) * kBristleSide + x];
                cell = std::max(cell, value);
            }
        }
    }
    return BrushTip::FromMask(kBristleSide, kBristleSide, std::move(mask), "Cerdas");
}

// Ruído de valor com interpolação, periódico no lado da textura.
double Grain(int x, int y, int cell) noexcept {
    const int cells = kCanvasSide / cell;
    const int gx = x / cell;
    const int gy = y / cell;
    const double fx = static_cast<double>(x % cell) / cell;
    const double fy = static_cast<double>(y % cell) / cell;
    const auto at = [cells, cell](int i, int j) { return Hash01(i % cells, j % cells, kGrainSeed + cell); };
    const double top = at(gx, gy) + (at(gx + 1, gy) - at(gx, gy)) * fx;
    const double bottom = at(gx, gy + 1) + (at(gx + 1, gy + 1) - at(gx, gy + 1)) * fx;
    return top + (bottom - top) * fy;
}

// Máscara no modo Subtrair: 0 = pico da tela (pega tinta), valores altos = vales.
BrushTipPtr MakeCanvasTexture() {
    std::vector<uint8_t> mask(static_cast<size_t>(kCanvasSide) * kCanvasSide, 0);
    for (int y = 0; y < kCanvasSide; ++y) {
        for (int x = 0; x < kCanvasSide; ++x) {
            const bool over = ((x / kThreadPeriod) + (y / kThreadPeriod)) % 2 == 0;
            const int across = over ? (x % kThreadPeriod) : (y % kThreadPeriod);
            const double ridge = std::sin((across + 0.5) / kThreadPeriod * kPi);
            const double depth = (1.0 - ridge) * kWeaveDepth + Grain(x, y, kGrainCell) * kGrainDepth +
                                 Grain(x, y, kClumpCell) * kClumpDepth;
            mask[static_cast<size_t>(y) * kCanvasSide + x] =
                static_cast<uint8_t>(std::clamp(depth, 0.0, 1.0) * 255.0);
        }
    }
    return BrushTip::FromMask(kCanvasSide, kCanvasSide, std::move(mask), "Tela");
}

// Papel do Lápis Sketch: o mesmo gerador da fonte "Papel" do editor, invertido para o formato da
// máscara no modo Subtrair (0 = pico do papel, que pega tinta; 255 = vale). Periódico, sem emenda.
BrushTipPtr MakePaperTexture() {
    const std::vector<uint8_t> brightness = GenerateProceduralTexture(
        TextureSource::Paper, kPaperTextureSide, kPaperTextureDetail, kPaperTextureSeed);
    std::vector<uint8_t> mask(brightness.size());
    for (std::size_t i = 0; i < brightness.size(); ++i) {
        mask[i] = static_cast<uint8_t>(kMaxValue - brightness[i]);
    }
    return BrushTip::FromMask(kPaperTextureSide, kPaperTextureSide, std::move(mask), "Papel");
}

} // namespace

BrushTipPtr BuiltinBrushTip(std::string_view path) {
    if (path == kBristleTipPath) {
        static const BrushTipPtr bristle = MakeBristleTip();
        return bristle;
    }
    if (path == kCanvasTexturePath) {
        static const BrushTipPtr canvas = MakeCanvasTexture();
        return canvas;
    }
    if (path == kPaperTexturePath) {
        static const BrushTipPtr paper = MakePaperTexture();
        return paper;
    }
    return nullptr;
}

} // namespace Draw
