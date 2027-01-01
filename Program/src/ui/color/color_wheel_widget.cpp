#include "color_wheel_widget.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include "../../core/base/types.hpp"
#include "../../core/effects/blend_pixel_math.hpp"
#include <cmath>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kChannelMax = 255;

} // namespace

ColorWheelWidget::ColorWheelWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumSize(140, 140);
    primary_color_ = Color32(118, 91, 168, 255); // Roxo moderno de destaque (#765ba8)
    secondary_color_ = Color32(255, 255, 255, 255);

    hex_input_ = new QLineEdit(this);
    hex_input_->setAlignment(Qt::AlignCenter);
    hex_input_->setMaxLength(7);
    LiveTheme::Style(*hex_input_, []() { return ThemeProject::WorkspaceWidgetsTheme::ColorWheelHexInputStyle(); });
    connect(hex_input_, &QLineEdit::textEdited, this, &ColorWheelWidget::OnHexEdited);
    SetupShapeMenu();

    SetColor(primary_color_);
}

ColorWheelWidget::~ColorWheelWidget() {
    delete loupe_;
}

void ColorWheelWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    PlaceHeaderWidgets();
}

void ColorWheelWidget::SyncHexDisplay() {
    emit shownColorChanged();
    if (!hex_input_ || hex_input_->hasFocus()) {
        return;
    }
    Color32 c = CurrentColor();
    if (grayscale_) {
        c = GrayscaleOf(c);
    }
    hex_input_->setText(ColorHexText(c));
}

void ColorWheelWidget::OnHexEdited(const QString& text) {
    QString clean = text.trimmed();
    if (!clean.startsWith('#')) {
        clean = "#" + clean;
    }
    if (clean.length() == 7 && QColor::isValidColorName(clean)) {
        QColor qc(clean);
        Color32 col(qc.red(), qc.green(), qc.blue(), 255);
        if (grayscale_) {
            col = GrayscaleOf(col);
            val_ = static_cast<float>(col.r) / static_cast<float>(kChannelMax);
        } else {
            if (qc.hsvHueF() >= 0.0f) {
                hue_ = static_cast<float>(qc.hsvHueF() * 360.0f);
            }
            sat_ = qc.hsvSaturationF();
            val_ = qc.valueF();
        }
        if (is_secondary_active_) {
            secondary_color_ = col;
        } else {
            primary_color_ = col;
        }
        RegenerateSvCache();
        update();
        emit colorChanged(CurrentColor());
    }
}

void ColorWheelWidget::SetColor(Color32 color) {
    if (color.a == 0) {
        is_transparent_active_ = true;
        emit shownColorChanged();
        update();
        return;
    }
    is_transparent_active_ = false;
    emit shownColorChanged();
    if (is_internal_update_ || drag_target_ != ColorWheelDragTarget::None) {
        return;
    }

    if (is_secondary_active_) {
        secondary_color_ = color;
    } else {
        primary_color_ = color;
    }

    QColor qcol(color.r, color.g, color.b);
    if (qcol.hsvHueF() >= 0.0f) {
        hue_ = static_cast<float>(qcol.hsvHueF() * 360.0f);
    }
    sat_ = qcol.hsvSaturationF();
    val_ = qcol.valueF();

    RegenerateSvCache();
    SyncHexDisplay();
    update();
}

void ColorWheelWidget::SetPaletteColors(Color32 primary, Color32 secondary, bool transparent_active) {
    primary_color_ = primary;
    secondary_color_ = secondary;
    layer_primary_ = primary;
    layer_secondary_ = secondary;
    is_secondary_active_ = false;
    SetColor(primary);
    is_transparent_active_ = transparent_active;
    emit shownColorChanged();
    update();
}

void ColorWheelWidget::SwapColors() noexcept {
    is_transparent_active_ = false;
    is_secondary_active_ = !is_secondary_active_;
    Color32 active = CurrentColor();
    QColor qcol(active.r, active.g, active.b);
    if (qcol.hsvHueF() >= 0.0f) {
        hue_ = static_cast<float>(qcol.hsvHueF() * 360.0f);
    }
    sat_ = qcol.hsvSaturationF();
    val_ = qcol.valueF();
    RegenerateSvCache();
    SyncHexDisplay();
    update();

    is_internal_update_ = true;
    emit colorChanged(active);
    is_internal_update_ = false;
}

void ColorWheelWidget::ToggleTransparent() noexcept {
    is_transparent_active_ = !is_transparent_active_;
    emit shownColorChanged();
    update();
    is_internal_update_ = true;
    emit colorChanged(CurrentColor());
    is_internal_update_ = false;
}

QRectF ColorWheelWidget::GetPrimaryChipBounds() const noexcept {
    return QRectF(6.0f, 6.0f, 20.0f, 20.0f);
}

QRectF ColorWheelWidget::GetSecondaryChipBounds() const noexcept {
    return QRectF(16.0f, 14.0f, 20.0f, 20.0f);
}

QRectF ColorWheelWidget::GetSwapButtonBounds() const noexcept {
    return QRectF(40.0f, 8.0f, 18.0f, 18.0f);
}

QRectF ColorWheelWidget::GetTransparentChipBounds() const noexcept {
    return QRectF(62.0f, 8.0f, 18.0f, 18.0f);
}

void ColorWheelWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    QPointF pos = event->position();

    if (GetSwapButtonBounds().contains(pos)) {
        SwapColors();
        return;
    }
    if (GetTransparentChipBounds().contains(pos)) {
        ToggleTransparent();
        return;
    }
    if (GetPrimaryChipBounds().contains(pos)) {
        is_secondary_active_ = false;
        is_transparent_active_ = false;
        SetColor(primary_color_);
        emit colorChanged(CurrentColor());
        return;
    }
    if (GetSecondaryChipBounds().contains(pos)) {
        is_secondary_active_ = true;
        is_transparent_active_ = false;
        SetColor(secondary_color_);
        emit colorChanged(CurrentColor());
        return;
    }

    drag_target_ = HitTest(pos);
    const Color32 active = ActiveStoredColor();
    color_before_drag_ = grayscale_ ? GrayscaleOf(active) : active;
    UpdateFromMouse(pos);
}

void ColorWheelWidget::mouseMoveEvent(QMouseEvent* event) {
    UpdateFromMouse(event->position());
}

void ColorWheelWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        drag_target_ = ColorWheelDragTarget::None;
        HideLoupe();
    }
}

void ColorWheelWidget::UpdateCurrentColor() {
    Color32 c;
    if (grayscale_) {
        const int channel = std::clamp(
            static_cast<int>(std::lround(static_cast<double>(val_) * kChannelMax)), 0, kChannelMax);
        c = Color32(static_cast<uint8_t>(channel), static_cast<uint8_t>(channel),
                    static_cast<uint8_t>(channel), 255);
    } else {
        const QColor qc = QColor::fromHsvF(hue_ / 360.0f, sat_, val_);
        c = Color32(qc.red(), qc.green(), qc.blue(), 255);
    }
    if (is_secondary_active_) {
        secondary_color_ = c;
    } else {
        primary_color_ = c;
    }
    is_transparent_active_ = false;

    SyncHexDisplay();
    update();
    is_internal_update_ = true;
    emit colorChanged(c);
    is_internal_update_ = false;
}

void ColorWheelWidget::SetGrayscale(bool on) {
    if (grayscale_ == on) {
        return;
    }
    grayscale_ = on;
    drag_target_ = ColorWheelDragTarget::None;
    HideLoupe();
    if (on) {
        layer_primary_ = primary_color_;
        layer_secondary_ = secondary_color_;
    } else {
        RestoreLayerColors();
    }
    SyncHexDisplay();
    update();
}

void ColorWheelWidget::RestoreLayerColors() {
    const Color32 on_mask = CurrentColor();
    const Color32 stored = ActiveStoredColor();
    primary_color_ = layer_primary_;
    secondary_color_ = layer_secondary_;
    const Color32 active = ActiveStoredColor();
    if (active != stored) {
        const QColor color(active.r, active.g, active.b);
        if (color.hsvHueF() >= 0.0f) {
            hue_ = static_cast<float>(color.hsvHueF() * ColorWheelGeometry::kFullTurnDeg);
        }
        sat_ = color.hsvSaturationF();
        val_ = color.valueF();
    }
    if (CurrentColor() != on_mask) {
        is_internal_update_ = true;
        emit colorChanged(CurrentColor());
        is_internal_update_ = false;
    }
}

Color32 ColorWheelWidget::GrayscaleOf(Color32 color) const noexcept {
    const float luma = BlendPixelMath::Luma(static_cast<float>(color.r), static_cast<float>(color.g),
                                            static_cast<float>(color.b));
    const int channel = std::clamp(static_cast<int>(std::lround(luma)), 0, kChannelMax);
    return Color32(static_cast<uint8_t>(channel), static_cast<uint8_t>(channel),
                   static_cast<uint8_t>(channel), color.a);
}

double ColorWheelWidget::GrayValue01() const noexcept {
    return static_cast<double>(GrayscaleOf(ActiveStoredColor()).r) / static_cast<double>(kChannelMax);
}

} // namespace Draw
