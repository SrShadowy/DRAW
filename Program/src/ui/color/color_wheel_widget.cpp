#include "color_wheel_widget.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include "../../core/base/types.hpp"
#include <cmath>
#include <algorithm>

namespace Draw {

ColorWheelWidget::ColorWheelWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumSize(140, 140);
    primary_color_ = Color32(118, 91, 168, 255); // Roxo moderno de destaque (#765ba8)
    secondary_color_ = Color32(255, 255, 255, 255);

    hex_input_ = new QLineEdit(this);
    hex_input_->setAlignment(Qt::AlignCenter);
    hex_input_->setMaxLength(7);
    hex_input_->setStyleSheet(ThemeProject::WorkspaceWidgetsTheme::ColorWheelHexInputStyle());
    connect(hex_input_, &QLineEdit::textEdited, this, &ColorWheelWidget::OnHexEdited);
    SetupShapeMenu();

    SetColor(primary_color_);
}

void ColorWheelWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    PlaceHeaderWidgets();
}

void ColorWheelWidget::SyncHexDisplay() {
    if (!hex_input_ || hex_input_->hasFocus()) {
        return;
    }
    Color32 c = CurrentColor();
    hex_input_->setText(QString("#%1%2%3")
        .arg(c.r, 2, 16, QChar('0'))
        .arg(c.g, 2, 16, QChar('0'))
        .arg(c.b, 2, 16, QChar('0')).toUpper());
}

void ColorWheelWidget::OnHexEdited(const QString& text) {
    QString clean = text.trimmed();
    if (!clean.startsWith('#')) {
        clean = "#" + clean;
    }
    if (clean.length() == 7 && QColor::isValidColorName(clean)) {
        QColor qc(clean);
        Color32 col(qc.red(), qc.green(), qc.blue(), 255);
        if (is_secondary_active_) {
            secondary_color_ = col;
        } else {
            primary_color_ = col;
        }
        if (qc.hsvHueF() >= 0.0f) {
            hue_ = static_cast<float>(qc.hsvHueF() * 360.0f);
        }
        sat_ = qc.hsvSaturationF();
        val_ = qc.valueF();
        RegenerateSvCache();
        update();
        emit colorChanged(CurrentColor());
    }
}

void ColorWheelWidget::SetColor(Color32 color) {
    if (color.a == 0) {
        is_transparent_active_ = true;
        update();
        return;
    }
    is_transparent_active_ = false;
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
    is_secondary_active_ = false;
    SetColor(primary);
    is_transparent_active_ = transparent_active;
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
    UpdateFromMouse(pos);
}

void ColorWheelWidget::mouseMoveEvent(QMouseEvent* event) {
    UpdateFromMouse(event->position());
}

void ColorWheelWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        drag_target_ = ColorWheelDragTarget::None;
    }
}

void ColorWheelWidget::UpdateHueFromMouse(const QPointF& pos) {
    hue_ = static_cast<float>(ColorWheelGeometry::AngleDeg(ShapeLayout().center, pos));
    RegenerateSvCache();
    UpdateCurrentColor();
}

void ColorWheelWidget::UpdateSvFromMouse(const QPointF& pos) {
    QRectF sv_rect = ShapeLayout().sv_rect;
    sat_ = std::clamp(static_cast<float>((pos.x() - sv_rect.left()) / sv_rect.width()), 0.0f, 1.0f);
    val_ = std::clamp(static_cast<float>(1.0f - (pos.y() - sv_rect.top()) / sv_rect.height()), 0.0f, 1.0f);
    UpdateCurrentColor();
}

void ColorWheelWidget::UpdateCurrentColor() {
    QColor qc = QColor::fromHsvF(hue_ / 360.0f, sat_, val_);
    Color32 c(qc.red(), qc.green(), qc.blue(), 255);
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

} // namespace Draw
