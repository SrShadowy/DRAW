#include "color_wheel_widget.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include "../common/ui_icons.hpp"
#include "../../core/types.hpp"
#include <QPainter>
#include <QPainterPath>
#include <QConicalGradient>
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

    SetColor(primary_color_);
}

void ColorWheelWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (hex_input_) {
        hex_input_->setGeometry(width() - 74, 6, 68, 22);
    }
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

QRectF ColorWheelWidget::GetWheelBounds() const noexcept {
    float top_margin = 36.0f;
    float avail_h = std::max(60.0f, height() - top_margin - 8.0f);
    float side = std::max(60.0f, std::min(static_cast<float>(width()) - 16.0f, avail_h));
    float cx = width() * 0.5f;
    float cy = top_margin + avail_h * 0.5f;
    float r = (side * 0.5f) - 4.0f;
    return QRectF(cx - r, cy - r, r * 2.0f, r * 2.0f);
}

QRectF ColorWheelWidget::GetSvBounds() const noexcept {
    QRectF wb = GetWheelBounds();
    float inner_r = (wb.width() * 0.5f) - 18.0f;
    float sq_size = inner_r * 1.24f;
    return QRectF(wb.center().x() - sq_size * 0.5f, wb.center().y() - sq_size * 0.5f, sq_size, sq_size);
}

void ColorWheelWidget::RegenerateSvCache() {
    if (std::abs(cached_hue_ - hue_) < 0.1f && !sv_image_cache_.isNull()) {
        return;
    }

    constexpr int RESOLUTION = 128;
    if (sv_image_cache_.size() != QSize(RESOLUTION, RESOLUTION)) {
        sv_image_cache_ = QImage(RESOLUTION, RESOLUTION, QImage::Format_RGB32);
    }

    float norm_hue = std::clamp(hue_ / 360.0f, 0.0f, 0.9999f);
    for (int y = 0; y < RESOLUTION; ++y) {
        float v = 1.0f - (static_cast<float>(y) / (RESOLUTION - 1));
        QRgb* scan = reinterpret_cast<QRgb*>(sv_image_cache_.scanLine(y));
        for (int x = 0; x < RESOLUTION; ++x) {
            float s = static_cast<float>(x) / (RESOLUTION - 1);
            scan[x] = QColor::fromHsvF(norm_hue, s, v).rgb();
        }
    }
    cached_hue_ = hue_;
}

void ColorWheelWidget::PaintColorChips(QPainter& painter) {
    QRectF s_chip = GetSecondaryChipBounds();
    painter.fillRect(s_chip, QColor(secondary_color_.r, secondary_color_.g, secondary_color_.b));
    painter.setPen(QPen((is_secondary_active_ && !is_transparent_active_) ? QColor(74, 144, 226) : QColor(30, 30, 30), 1.5));
    painter.drawRect(s_chip);

    QRectF p_chip = GetPrimaryChipBounds();
    painter.fillRect(p_chip, QColor(primary_color_.r, primary_color_.g, primary_color_.b));
    painter.setPen(QPen((!is_secondary_active_ && !is_transparent_active_) ? QColor(74, 144, 226) : QColor(30, 30, 30), 1.5));
    painter.drawRect(p_chip);

    const QRect swap_btn = GetSwapButtonBounds().toAlignedRect();
    UiIcons::Swap(swap_btn.height()).paint(&painter, swap_btn);

    QRectF t_chip = GetTransparentChipBounds();
    static QPixmap chk;
    if (chk.isNull()) {
        chk = QPixmap(8, 8);
        QPainter cp(&chk);
        cp.fillRect(0, 0, 4, 4, QColor(200, 200, 200));
        cp.fillRect(4, 0, 4, 4, Qt::white);
        cp.fillRect(0, 4, 4, 4, Qt::white);
        cp.fillRect(4, 4, 4, 4, QColor(200, 200, 200));
    }
    painter.fillRect(t_chip, QBrush(chk));
    painter.setPen(QPen(is_transparent_active_ ? QColor(74, 144, 226) : QColor(40, 40, 40), 1.5));
    painter.drawRect(t_chip);
}

void ColorWheelWidget::PaintHueRing(QPainter& painter) {
    QRectF wb = GetWheelBounds();
    float cx = wb.center().x();
    float cy = wb.center().y();
    float outer_r = wb.width() * 0.5f;
    float inner_r = outer_r - 18.0f;

    QConicalGradient grad(cx, cy, 0.0);
    for (int deg = 0; deg <= 360; deg += 30) {
        grad.setColorAt(deg / 360.0, QColor::fromHsv(deg % 360, 255, 255));
    }
    QPainterPath ringPath;
    QPainterPath innerPath;
    ringPath.addEllipse(QPointF(cx, cy), outer_r, outer_r);
    innerPath.addEllipse(QPointF(cx, cy), inner_r, inner_r);
    painter.fillPath(ringPath.subtracted(innerPath), grad);
    painter.setPen(QColor(30, 30, 30));
    painter.drawEllipse(QPointF(cx, cy), outer_r, outer_r);
    painter.drawEllipse(QPointF(cx, cy), inner_r, inner_r);

    float hue_rad = static_cast<float>(DegToRad(hue_));
    float ind_r = (outer_r + inner_r) * 0.5f;
    float ind_x = cx + ind_r * std::cos(hue_rad);
    float ind_y = cy - ind_r * std::sin(hue_rad);
    painter.setPen(QPen(Qt::black, 2.5));
    painter.drawEllipse(QPointF(ind_x, ind_y), 4.5, 4.5);
    painter.setPen(QPen(Qt::white, 1.5));
    painter.drawEllipse(QPointF(ind_x, ind_y), 4.5, 4.5);
}

void ColorWheelWidget::PaintSvSquare(QPainter& painter) {
    RegenerateSvCache();
    QRectF sv_rect = GetSvBounds();
    painter.drawImage(sv_rect, sv_image_cache_);
    painter.setPen(QPen(QColor(40, 40, 40), 1.5));
    painter.drawRect(sv_rect);

    float sel_x = sv_rect.left() + sat_ * sv_rect.width();
    float sel_y = sv_rect.top() + (1.0f - val_) * sv_rect.height();
    painter.setPen(QPen(Qt::black, 2.5));
    painter.drawEllipse(QPointF(sel_x, sel_y), 4.0, 4.0);
    painter.setPen(QPen(Qt::white, 1.5));
    painter.drawEllipse(QPointF(sel_x, sel_y), 4.0, 4.0);
}

void ColorWheelWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    PaintColorChips(painter);
    PaintHueRing(painter);
    PaintSvSquare(painter);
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

    QRectF wb = GetWheelBounds();
    float cx = wb.center().x();
    float cy = wb.center().y();
    float dx = pos.x() - cx;
    float dy = pos.y() - cy;
    float dist = std::sqrt(dx * dx + dy * dy);
    float outer_r = wb.width() * 0.5f;
    float inner_r = outer_r - 18.0f;

    if (dist >= inner_r - 3.0f && dist <= outer_r + 3.0f) {
        drag_target_ = ColorWheelDragTarget::HueRing;
        UpdateHueFromMouse(pos);
    } else if (GetSvBounds().adjusted(-2, -2, 2, 2).contains(pos)) {
        drag_target_ = ColorWheelDragTarget::SvSquare;
        UpdateSvFromMouse(pos);
    }
}

void ColorWheelWidget::mouseMoveEvent(QMouseEvent* event) {
    if (drag_target_ == ColorWheelDragTarget::HueRing) {
        UpdateHueFromMouse(event->position());
    } else if (drag_target_ == ColorWheelDragTarget::SvSquare) {
        UpdateSvFromMouse(event->position());
    }
}

void ColorWheelWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        drag_target_ = ColorWheelDragTarget::None;
    }
}

void ColorWheelWidget::UpdateHueFromMouse(const QPointF& pos) {
    QRectF wb = GetWheelBounds();
    float dx = pos.x() - wb.center().x();
    float dy = pos.y() - wb.center().y();
    float deg = static_cast<float>(RadToDeg(std::atan2(-dy, dx)));
    if (deg < 0.0f) {
        deg += 360.0f;
    }
    hue_ = deg;
    RegenerateSvCache();
    UpdateCurrentColor();
}

void ColorWheelWidget::UpdateSvFromMouse(const QPointF& pos) {
    QRectF sv_rect = GetSvBounds();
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
