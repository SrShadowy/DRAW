#include "brush_pattern_generators.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace Draw {

namespace {

constexpr int kMaxValue = 255;
constexpr double kHundred = 100;
constexpr double kPixelCenter = static_cast<double>(1) / 2;

double Percent(double value, int percent) {
    return value * percent / kHundred;
}
constexpr int kLaceScallops = 4;   // arcos por repetição

// Máscara a partir de uma distância com sinal (negativa = dentro), borda de 1 px.
std::shared_ptr<BrushTip> FromDistance(int w, int h, const char* name,
                                       const std::function<double(double, double)>& distance) {
    std::vector<uint8_t> mask(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const double d = distance(x + kPixelCenter, y + kPixelCenter);
            const double cover = std::clamp<double>(kPixelCenter - d, 0, 1);
            mask[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(std::lround(cover * kMaxValue));
        }
    }
    return BrushTip::FromMask(w, h, std::move(mask), name);
}

// Anel: distância até a circunferência de raio r, menos meia espessura.
double Ring(double dx, double dy, double r, double thickness) {
    return std::abs(std::hypot(dx, dy) - r) - thickness / 2;
}

// Anel oval (elipse aproximada por escala no eixo y).
double OvalRing(double dx, double dy, double rx, double ry, double thickness) {
    const double k = rx / ry;
    return std::abs(std::hypot(dx, dy * k) - rx) / std::max<double>(1, (k + 1) / 2) - thickness / 2;
}

// Retângulo de cantos redondos centrado: meia largura hw, meia altura hh, raio do canto r.
double RoundBox(double dx, double dy, double hw, double hh, double r) {
    const double qx = std::abs(dx) - (hw - r);
    const double qy = std::abs(dy) - (hh - r);
    return std::hypot(std::max<double>(qx, 0), std::max<double>(qy, 0)) + std::min<double>(std::max(qx, qy), 0) - r;
}

} // namespace

std::shared_ptr<BrushTip> MakeLaceStrip(int width, int height) {
    const double period = static_cast<double>(width) / kLaceScallops;
    const double band = Percent(height, 12);            // barra do topo
    const double arc_r = Percent(period, 42);             // raio do arco
    const double arc_cy = band + Percent(height, 8);    // centro do arco (logo abaixo da barra)
    const double line = std::max<double>(2, Percent(height, 5));
    const double eyelet_r = Percent(period, 14);
    const double eyelet_cy = arc_cy + Percent(arc_r, 45);
    return FromDistance(width, height, "Renda", [=](double x, double y) {
        const double local = std::fmod(x, period) - period / 2;   // repete a cada período
        const double top = y - band;                                // barra: y < band
        double d = top;
        // Arco pendurado: só a metade de baixo do anel.
        if (y >= arc_cy) {
            d = std::min(d, Ring(local, y - arc_cy, arc_r, line));
        }
        // Hastes que prendem o arco na barra, nas bordas de cada período.
        d = std::min(d, std::max(std::abs(std::abs(local) - arc_r) - line / 2, y - arc_cy));
        // Ilhós (anel pequeno) no meio do arco.
        d = std::min(d, Ring(local, y - eyelet_cy, eyelet_r, line));
        return d;
    });
}

std::vector<std::shared_ptr<BrushTip>> MakeChainLinks(int size) {
    const double c = static_cast<double>(size) / 2;
    const double thickness = Percent(size, 10);
    auto front = FromDistance(size, size, "Elo de frente", [=](double x, double y) {
        return OvalRing(x - c, y - c, Percent(size, 44), Percent(size, 26), thickness);
    });
    auto side = FromDistance(size, size, "Elo de lado", [=](double x, double y) {
        return RoundBox(x - c, y - c, Percent(size, 46), thickness, thickness);
    });
    return {front, side};
}

} // namespace Draw
