#pragma once

#include "../base/types.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

// Estado de visualização de tela da viewport (pan, zoom, rotação, flip)
// Desacoplado do modelo de dados Canvas (Invariante I7)
struct ViewState {
    static constexpr double kMinZoom = 0.01;
    static constexpr double kMaxZoom = 32.0;

    Vec2 pan{0.0, 0.0};
    double zoom = 1.0;
    double rotation_rad = 0.0;
    bool flip_horizontal = false;
    // F28: filtro de exibicao (preto e branco). Nao e estado do documento (I7): nao entra em
    // .draw, historico, coop ou exportacao; cada janela guarda o seu via ApplyViewState.
    bool grayscale_view = false;
    // F69: o mesmo, com a folha em poucos tons de cinza. Vale no lugar do preto e branco.
    bool tones_view = false;

    void SetGrayscaleView(bool on) noexcept { grayscale_view = on; }
    [[nodiscard]] bool IsGrayscaleView() const noexcept { return grayscale_view; }

    void SetZoom(double z) noexcept {
        zoom = std::clamp(z, kMinZoom, kMaxZoom);
    }

    void SetPan(Vec2 p) noexcept {
        pan = p;
    }

    static double NormalizeRotationRad(double rad) noexcept {
        
        constexpr double kPi = 3.14159265358979323846;
        constexpr double kTwoPi = 2.0 * kPi;

        double norm = std::fmod(rad, kTwoPi);
        if (norm > kPi) {
            norm -= kTwoPi;
        } else if (norm <= -kPi) {
            norm += kTwoPi;
        }
        return norm;
    }

    void SetRotation(double rad) noexcept {
        rotation_rad = NormalizeRotationRad(rad);
    }

    void SetRotationAt(double rad, Vec2 screen_anchor, Vec2 screen_center, int32_t canvas_width, int32_t canvas_height) noexcept {
        // Preserva o ponto do canvas sob a âncora de tela (cursor do mouse/caneta):
        // Mapeia a âncora para o canvas antes da rotação, altera o ângulo e ajusta a translação (pan)
        // para que o mesmo pixel do canvas permaneça exatamente sob a âncora.
        Vec2 pt = ScreenToCanvas(screen_anchor, screen_center, canvas_width, canvas_height);
        rotation_rad = NormalizeRotationRad(rad);

        double cx = pt.x - (static_cast<double>(canvas_width) * 0.5);
        double cy = pt.y - (static_cast<double>(canvas_height) * 0.5);
        if (flip_horizontal) {
            cx = -cx;
        }
        cx *= zoom;
        cy *= zoom;
        double cos_rot = std::cos(rotation_rad);
        double sin_rot = std::sin(rotation_rad);
        double rx = cx * cos_rot - cy * sin_rot;
        double ry = cx * sin_rot + cy * cos_rot;

        pan = (screen_anchor - screen_center) - Vec2(rx, ry);
    }

    void ToggleHorizontalFlipAt(Vec2 screen_anchor, Vec2 screen_center, int32_t canvas_width, int32_t canvas_height) noexcept {
        // Preserva o ponto focal do documento sob a âncora de tela (cursor do mouse/caneta ou centro):
        // Mapeia a âncora para coordenadas de canvas antes do flip, inverte a orientação horizontal
        // e calcula a nova translação para que o mesmo pixel de canvas permaneça exatamente sob a âncora.
        Vec2 pt = ScreenToCanvas(screen_anchor, screen_center, canvas_width, canvas_height);
        flip_horizontal = !flip_horizontal;

        double cx = pt.x - (static_cast<double>(canvas_width) * 0.5);
        double cy = pt.y - (static_cast<double>(canvas_height) * 0.5);
        if (flip_horizontal) {
            cx = -cx;
        }
        cx *= zoom;
        cy *= zoom;
        double cos_rot = std::cos(rotation_rad);
        double sin_rot = std::sin(rotation_rad);
        double rx = cx * cos_rot - cy * sin_rot;
        double ry = cx * sin_rot + cy * cos_rot;

        pan = (screen_anchor - screen_center) - Vec2(rx, ry);
    }

    void ToggleHorizontalFlip() noexcept {
        Vec2 zero(0.0, 0.0);
        ToggleHorizontalFlipAt(zero, zero, 0, 0);
    }

    void SetHorizontalFlipped(bool f) noexcept {
        if (flip_horizontal != f) {
            ToggleHorizontalFlip();
        }
    }

    // Mapeia coordenadas de tela para coordenadas do documento
    [[nodiscard]] Vec2 ScreenToCanvas(Vec2 screen_pos, Vec2 screen_center, int32_t canvas_width, int32_t canvas_height) const noexcept {
        Vec2 p = screen_pos - screen_center - pan;
        double cos_a = std::cos(-rotation_rad);
        double sin_a = std::sin(-rotation_rad);
        double rx = p.x * cos_a - p.y * sin_a;
        double ry = p.x * sin_a + p.y * cos_a;
        if (flip_horizontal) {
            rx = -rx;
        }
        double cx = rx / zoom + (static_cast<double>(canvas_width) * 0.5);
        double cy = ry / zoom + (static_cast<double>(canvas_height) * 0.5);
        return Vec2(cx, cy);
    }

    // Mapeia coordenadas do documento para coordenadas de tela
    [[nodiscard]] Vec2 CanvasToScreen(Vec2 canvas_pos, Vec2 screen_center, int32_t canvas_width, int32_t canvas_height) const noexcept {
        double cx = canvas_pos.x - (static_cast<double>(canvas_width) * 0.5);
        double cy = canvas_pos.y - (static_cast<double>(canvas_height) * 0.5);
        if (flip_horizontal) {
            cx = -cx;
        }
        cx *= zoom;
        cy *= zoom;
        double cos_a = std::cos(rotation_rad);
        double sin_a = std::sin(rotation_rad);
        double rx = cx * cos_a - cy * sin_a;
        double ry = cx * sin_a + cy * cos_a;
        return Vec2(rx, ry) + screen_center + pan;
    }
};

} // namespace Draw
