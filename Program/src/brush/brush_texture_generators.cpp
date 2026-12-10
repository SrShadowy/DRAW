#include "brush_texture_generators.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

constexpr int kMaxValue = 255;
constexpr double kHundred = 100;
constexpr int kNoiseOctaves = 4;
constexpr int kPaperOctaves = 3;
constexpr int kFiberStretch = 6;        // fibras do papel: células 6× mais largas que altas
constexpr int kPaperFiberPercent = 35;  // peso das fibras no grão
constexpr int kWeaveNoisePercent = 15;  // irregularidade da trama
constexpr int kDotJitterPercent = 20;   // quanto o centro do ponto anda dentro da célula
constexpr int kDotMinRadiusPercent = 20;
constexpr int kDotMaxRadiusPercent = 42;
constexpr int kHatchLinePercent = 35;   // espessura da linha, % do período

double Percent(double value, int percent) {
    return value * percent / kHundred;
}

// Hash inteiro (semente, x, y) -> [0, 1).
double Hash01(uint32_t seed, int32_t x, int32_t y) {
    uint32_t h = seed * 0x9E3779B1u ^ static_cast<uint32_t>(x) * 0x85EBCA77u ^ static_cast<uint32_t>(y) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return (h & 0xFFFFFFu) / static_cast<double>(0x1000000u);
}

double Smooth(double t) {
    return t * t * (3 - 2 * t);
}

int Wrap(int v, int n) {
    const int m = v % n;
    return m < 0 ? m + n : m;
}

// Ruído de valor periódico: grade de `cells_x` × `cells_y` células cobrindo o lado `size`.
double PeriodicValueNoise(double x, double y, int size, int cells_x, int cells_y, uint32_t seed) {
    const double fx = x * cells_x / size;
    const double fy = y * cells_y / size;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const double tx = Smooth(fx - x0);
    const double ty = Smooth(fy - y0);
    const auto at = [&](int i, int j) { return Hash01(seed, Wrap(i, cells_x), Wrap(j, cells_y)); };
    const double top = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx;
    const double bottom = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
    return top + (bottom - top) * ty;
}

// Soma de oitavas (cada uma com o dobro de células), normalizada para [0, 1].
double Fbm(double x, double y, int size, int cells, int octaves, uint32_t seed, int stretch = 1) {
    double sum = 0;
    double amp = 1;
    double norm = 0;
    for (int o = 0; o < octaves; ++o) {
        const int c = cells << o;
        sum += amp * PeriodicValueNoise(x, y, size, std::max(1, c / stretch), c, seed + static_cast<uint32_t>(o));
        norm += amp;
        amp /= 2;
    }
    return sum / norm;
}

// Quantas células de `detail` px cabem inteiras em `size` (mínimo 1): a periodicidade exige inteiro.
int CellsFor(int size, int detail) {
    return std::max(1, static_cast<int>(std::lround(static_cast<double>(size) / detail)));
}

double Weave(double x, double y, int size, int detail, uint32_t seed) {
    const int threads = CellsFor(size, detail) / 2 * 2;   // par: a trama fecha na borda
    const double cell = static_cast<double>(size) / std::max(2, threads);
    const int i = static_cast<int>(x / cell);
    const int j = static_cast<int>(y / cell);
    const double u = (x - i * cell) / cell;   // posição dentro da célula [0, 1)
    const double v = (y - j * cell) / cell;
    const bool horizontal_on_top = ((i + j) % 2) == 0;
    // Fio por cima: claro no meio, escurece nas bordas (sombra do fio vizinho).
    const double across = horizontal_on_top ? v : u;
    const double thread = std::sin(across * std::numbers::pi);
    const double noise = PeriodicValueNoise(x, y, size, std::max(2, threads * 2), std::max(2, threads * 2), seed);
    return std::clamp<double>(thread * (1 - Percent(1, kWeaveNoisePercent)) + noise * Percent(1, kWeaveNoisePercent), 0, 1);
}

double Hatch(double x, double y, int size, int detail) {
    const int lines = CellsFor(size, detail);
    const double period = static_cast<double>(size) / lines;
    const double phase = std::fmod(x + y, period) / period;   // diagonal 45°: periódica se o período divide o lado
    const double half_line = Percent(1, kHatchLinePercent) / 2;
    const double dist = std::abs(phase - static_cast<double>(1) / 2);
    return dist < half_line ? 0 : 1;   // linha escura sobre fundo claro
}

double Dots(double x, double y, int size, int detail, uint32_t seed) {
    const int cells = CellsFor(size, detail);
    const double cell = static_cast<double>(size) / cells;
    const int i = static_cast<int>(x / cell);
    const int j = static_cast<int>(y / cell);
    double brightness = 1;
    // O ponto de uma célula pode invadir as vizinhas: olha as 3×3 em volta (com volta nas bordas).
    for (int dj = -1; dj <= 1; ++dj) {
        for (int di = -1; di <= 1; ++di) {
            const int ci = Wrap(i + di, cells);
            const int cj = Wrap(j + dj, cells);
            const double jitter = Percent(cell, kDotJitterPercent);
            const double cx = (i + di + static_cast<double>(1) / 2) * cell + (Hash01(seed, ci, cj) * 2 - 1) * jitter;
            const double cy = (j + dj + static_cast<double>(1) / 2) * cell + (Hash01(seed + 1, ci, cj) * 2 - 1) * jitter;
            const double r = Percent(cell, kDotMinRadiusPercent) +
                             Hash01(seed + 2, ci, cj) * Percent(cell, kDotMaxRadiusPercent - kDotMinRadiusPercent);
            const double d = std::hypot(x - cx, y - cy);
            brightness = std::min(brightness, std::clamp<double>(d - r + static_cast<double>(1) / 2, 0, 1));
        }
    }
    return brightness;
}

} // namespace

std::vector<uint8_t> GenerateProceduralTexture(TextureSource source, int size, int detail, uint32_t seed) {
    if (source == TextureSource::Baked || source == TextureSource::Image || size <= 0) {
        return {};
    }
    detail = std::clamp(detail, kMinProceduralDetail, kMaxProceduralDetail);
    const int cells = CellsFor(size, detail);
    std::vector<uint8_t> out(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const double px = x + static_cast<double>(1) / 2;
            const double py = y + static_cast<double>(1) / 2;
            double v = 1;
            switch (source) {
                case TextureSource::Noise:
                    v = Fbm(px, py, size, cells, kNoiseOctaves, seed);
                    break;
                case TextureSource::Paper: {
                    const double grain = Fbm(px, py, size, cells * 2, kPaperOctaves, seed);
                    const double fibers = Fbm(px, py, size, cells, kPaperOctaves, seed + 7, kFiberStretch);
                    v = grain + (fibers - grain) * Percent(1, kPaperFiberPercent);
                    break;
                }
                case TextureSource::Canvas:
                    v = Weave(px, py, size, detail, seed);
                    break;
                case TextureSource::Hatch:
                    v = Hatch(px, py, size, detail);
                    break;
                case TextureSource::Dots:
                    v = Dots(px, py, size, detail, seed);
                    break;
                default:
                    break;
            }
            out[static_cast<size_t>(y) * size + x] = static_cast<uint8_t>(std::lround(std::clamp<double>(v, 0, 1) * kMaxValue));
        }
    }
    return out;
}

} // namespace Draw
