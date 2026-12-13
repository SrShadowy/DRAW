// ToolPanelWidget — F47: tamanho do pincel digitado na caixa ao lado do slider. Separado de
// tool_panel_widget.cpp (teto G5).
#include "tool_panel_widget.hpp"
#include "slider_value_edit.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// A mesma grade do slider de tamanho: uma casa decimal abaixo deste limite, inteiro a partir dele.
constexpr double kDecimalSizeLimitPx = 10;
constexpr double kDecimalSizeStepsPerPx = 10;

[[nodiscard]] double SnapBrushSize(double size_px) noexcept {
    const double clamped = std::clamp(size_px, kMinBrushSizePx, kMaxBrushSizePx);
    if (clamped < kDecimalSizeLimitPx) {
        return std::max(kMinBrushSizePx, std::round(clamped * kDecimalSizeStepsPerPx) / kDecimalSizeStepsPerPx);
    }
    return std::round(clamped);
}

} // namespace

bool ToolPanelWidget::OnSizeTyped(const QString& text) {
    double typed_px = 0;
    if (!SliderValueEdit::ParseNumber(text, typed_px)) {
        return false;
    }
    // O mesmo caminho dos botões de tamanho: valor exato em params_, slider e caixa acompanham.
    OnSizePresetClicked(SnapBrushSize(typed_px));
    return true;
}

} // namespace Draw
