#pragma once

#include "../base/types.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

// Configuração do efeito de borda/contorno, compartilhada pelo pincel e pelo efeito de grupo.
// Fica no engine (sem Qt) para que o mesmo contrato valha no traço, no compositor, no arquivo
// e no coop. Tudo desligado por padrão: nenhum traço nem composição muda sem escolha explícita.

inline constexpr double kMinBorderWidthPx = 0.5;
inline constexpr double kMaxBorderWidthPx = 64.0;
inline constexpr double kDefaultBorderWidthPx = 4.0;

class BorderEffect {
public:
    BorderEffect() noexcept = default;

    [[nodiscard]] bool Enabled() const noexcept { return enabled_; }
    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }

    [[nodiscard]] Color32 Color() const noexcept { return color_; }
    void SetColor(Color32 color) noexcept { color_ = color; }

    // Largura para FORA da silhueta, em pixels do canvas.
    [[nodiscard]] double WidthPx() const noexcept { return width_px_; }
    void SetWidthPx(double width) noexcept {
        width_px_ = std::isfinite(width) ? std::clamp(width, kMinBorderWidthPx, kMaxBorderWidthPx)
                                         : kDefaultBorderWidthPx;
    }

    // 1 = borda dura (o contorno do Photoshop); 0 = borda suave, que desaparece aos poucos como
    // uma ponta de aerógrafo. Valores intermediários mantêm o miolo duro e suavizam só a saída.
    [[nodiscard]] double Hardness() const noexcept { return hardness_; }
    void SetHardness(double hardness) noexcept {
        hardness_ = std::isfinite(hardness) ? std::clamp(hardness, 0.0, 1.0) : 1.0;
    }

    // Opacidade da borda, independente da opacidade do pincel ou da camada.
    [[nodiscard]] double Opacity() const noexcept { return opacity_; }
    void SetOpacity(double opacity) noexcept {
        opacity_ = std::isfinite(opacity) ? std::clamp(opacity, 0.0, 1.0) : 1.0;
    }

    [[nodiscard]] bool operator==(const BorderEffect& other) const noexcept {
        return enabled_ == other.enabled_ && color_ == other.color_ &&
               width_px_ == other.width_px_ && hardness_ == other.hardness_ &&
               opacity_ == other.opacity_;
    }

    // Cobertura da borda a uma distância `distance_px` para fora da silhueta: 0 dentro dela
    // (a tinta/camada cobre a borda) e 0 além da largura. Usado pelo carimbo e pelo compositor.
    [[nodiscard]] double AlphaAt(double distance_px) const noexcept {
        if (!enabled_ || opacity_ <= 0 || !std::isfinite(distance_px) ||
            distance_px <= 0 || distance_px >= width_px_) {
            return 0;
        }
        const double hard_zone = hardness_ * width_px_;
        if (distance_px <= hard_zone) {
            return opacity_;
        }
        const double span = width_px_ - hard_zone;
        const double t = span > 0 ? (width_px_ - distance_px) / span : 0;
        // Smoothstep: a mesma queda suave da ponta, sem salto na junção com a zona dura.
        return opacity_ * t * t * (3 - 2 * t);
    }

    // Raio externo de um carimbo cuja silhueta termina em `silhouette_radius`.
    [[nodiscard]] double OuterRadius(double silhouette_radius) const noexcept {
        return enabled_ ? silhouette_radius + width_px_ : silhouette_radius;
    }

private:
    bool enabled_ = false;
    Color32 color_{0, 0, 0, 255};
    double width_px_ = kDefaultBorderWidthPx;
    double hardness_ = 1.0;
    double opacity_ = 1.0;
};

} // namespace Draw
