#pragma once

#include "../tiles/sparse_grid.hpp"
#include "../base/types.hpp"
#include <algorithm>
#include <cstdint>

namespace Draw {

// F21h (ADR 002) — tinta molhada entre traços. Cada camada raster tem um plano de umidade
// (Layer::WetGrid), em ladrilhos Color32 como a máscara, para reaproveitar desfazer, snapshot,
// arquivo e coop. Uma célula guarda:
//   a       = quanto de tinta molhada há no pixel (0 = seco; o ladrilho todo em 0 é podado, I4);
//   r, g, b = `dry_at` em 24 bits: o valor do relógio de secagem do documento (Canvas::WetClock,
//             +1 por traço confirmado) a partir do qual a célula está seca.
// Secar não escreve nada: é o relógio que anda. Nos últimos kWetFadeStrokes traços a umidade cai
// linearmente até zero.
inline constexpr uint32_t kWetClockMax = 0xFFFFFFu;   // 24 bits em r, g, b
inline constexpr uint32_t kWetFadeStrokes = 4;
inline constexpr int kWetChannelShiftR = 16;
inline constexpr int kWetChannelShiftG = 8;
inline constexpr uint32_t kWetChannelMask = 0xFFu;
inline constexpr double kWetAmountMax = 255;
inline constexpr double kWetFull = 1;   // umidade / fator de pega cheios

[[nodiscard]] constexpr uint32_t WetDryAt(Color32 cell) noexcept {
    return (static_cast<uint32_t>(cell.r) << kWetChannelShiftR) |
           (static_cast<uint32_t>(cell.g) << kWetChannelShiftG) | static_cast<uint32_t>(cell.b);
}

[[nodiscard]] constexpr Color32 MakeWetCell(uint8_t amount, uint32_t dry_at) noexcept {
    const uint32_t d = std::min(dry_at, kWetClockMax);
    return Color32(static_cast<uint8_t>((d >> kWetChannelShiftR) & kWetChannelMask),
                   static_cast<uint8_t>((d >> kWetChannelShiftG) & kWetChannelMask),
                   static_cast<uint8_t>(d & kWetChannelMask), amount);
}

// Umidade da célula no relógio `now`, em [0, 1].
[[nodiscard]] inline double WetnessAt(Color32 cell, uint32_t now) noexcept {
    if (cell.a == 0) {
        return 0;
    }
    const uint32_t dry_at = WetDryAt(cell);
    if (now >= dry_at) {
        return 0;
    }
    const double left = static_cast<double>(dry_at - now) / static_cast<double>(kWetFadeStrokes);
    return (static_cast<double>(cell.a) / kWetAmountMax) * std::min(kWetFull, left);
}

// A célula ainda está molhada em algum ponto do futuro a partir de `now`?
[[nodiscard]] constexpr bool IsWetCell(Color32 cell, uint32_t now) noexcept {
    return cell.a != 0 && WetDryAt(cell) > now;
}

// Quanto o pincel pega do pixel de baixo, pela umidade dele: seco pesa `dry_pickup`, molhado pesa 1.
// `grid` nulo = tinta molhada desligada (fator 1, o comportamento de antes).
struct WetPickup {
    const SparseGrid* grid = nullptr;
    uint32_t now = 0;
    double dry_pickup = kWetFull;

    [[nodiscard]] bool Active() const noexcept { return grid != nullptr; }
    [[nodiscard]] double FactorFor(Color32 cell) const noexcept {
        return dry_pickup + (kWetFull - dry_pickup) * WetnessAt(cell, now);
    }
    // Um pixel só (amostra no centro do carimbo); laços por pixel leem a linha inteira antes.
    [[nodiscard]] double FactorAt(int32_t x, int32_t y) const noexcept {
        return grid ? FactorFor(grid->GetPixel(x, y)) : kWetFull;
    }
};

} // namespace Draw
