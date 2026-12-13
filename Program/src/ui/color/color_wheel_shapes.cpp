// ColorWheelWidget — F43: formato do seletor (menu e botão do cabeçalho), em que parte do formato o
// ponteiro caiu e como cada parte vira matiz, saturação e valor. Separado de color_wheel_widget.cpp
// (teto G5).
#include "color_wheel_widget.hpp"
#include "../common/ui_icons.hpp"
#include <QActionGroup>
#include <QContextMenuEvent>
#include <QMenu>
#include <QToolButton>
#include <algorithm>
#include <array>
#include <cmath>

namespace Draw {

namespace {

struct ShapeEntry {
    ColorWheelShape shape;
    const char* label;
};

constexpr std::array<ShapeEntry, kColorWheelShapeCount> kShapeEntries = {{
    {ColorWheelShape::RingSquare, "Anel e quadrado"},
    {ColorWheelShape::Triangle, "Triângulo"},
    {ColorWheelShape::Disc, "Esfera cromática"},
    {ColorWheelShape::Square, "Quadrado"},
}};

// Caixa hexadecimal, no canto direito do cabeçalho.
constexpr int kHexInputWidthPx = 68;
constexpr int kHexInputHeightPx = 22;
constexpr int kHexInputMarginPx = 6;
// Botão do formato, à esquerda da caixa hexadecimal; some quando não cabe ao lado das amostras.
constexpr int kShapeButtonSizePx = 20;
constexpr int kShapeButtonGapPx = 4;
constexpr int kShapeButtonIconPx = 10;
// Folga para pegar o anel e as outras partes com a caneta.
constexpr double kRingGrabSlackPx = 3;
constexpr double kAreaGrabSlackPx = 2;

[[nodiscard]] double Distance(const QPointF& a, const QPointF& b) noexcept {
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

} // namespace

void ColorWheelWidget::SetupShapeMenu() {
    shape_menu_ = new QMenu(this);
    auto* group = new QActionGroup(shape_menu_);
    group->setExclusive(true);
    for (const ShapeEntry& entry : kShapeEntries) {
        QAction* action = shape_menu_->addAction(QString::fromUtf8(entry.label));
        action->setCheckable(true);
        action->setData(static_cast<int>(entry.shape));
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, shape = entry.shape]() {
            SetShape(shape);
        });
    }

    shape_button_ = new QToolButton(this);
    shape_button_->setIcon(UiIcons::Triangle(Qt::DownArrow, kShapeButtonIconPx));
    shape_button_->setAutoRaise(true);
    shape_button_->setFocusPolicy(Qt::NoFocus);
    shape_button_->setToolTip("Formato do seletor de cor");
    connect(shape_button_, &QToolButton::clicked, this, [this]() {
        shape_menu_->popup(shape_button_->mapToGlobal(QPoint(0, shape_button_->height())));
    });
    SyncShapeMenu();
}

void ColorWheelWidget::SyncShapeMenu() {
    for (QAction* action : shape_menu_->actions()) {
        action->setChecked(action->data().toInt() == static_cast<int>(shape_));
    }
}

void ColorWheelWidget::PlaceHeaderWidgets() {
    const int hex_left = width() - kHexInputMarginPx - kHexInputWidthPx;
    if (hex_input_) {
        hex_input_->setGeometry(hex_left, kHexInputMarginPx, kHexInputWidthPx, kHexInputHeightPx);
    }
    if (shape_button_) {
        const int left = hex_left - kShapeButtonGapPx - kShapeButtonSizePx;
        shape_button_->setGeometry(left, kHexInputMarginPx, kShapeButtonSizePx, kShapeButtonSizePx);
        shape_button_->setVisible(left >= GetTransparentChipBounds().right() + kShapeButtonGapPx);
    }
}

void ColorWheelWidget::contextMenuEvent(QContextMenuEvent* event) {
    shape_menu_->popup(event->globalPos());
}

void ColorWheelWidget::SetShape(ColorWheelShape shape) {
    if (static_cast<uint8_t>(shape) >= kColorWheelShapeCount || shape == shape_) {
        return;
    }
    shape_ = shape;
    drag_target_ = ColorWheelDragTarget::None;
    SyncShapeMenu();
    update();
    emit shapeChanged(shape_);
}

void ColorWheelWidget::StepColor(double hue_deg, double saturation, double value) {
    const double turn = ColorWheelGeometry::kFullTurnDeg;
    const double wrapped = std::fmod(std::fmod(hue_ + hue_deg, turn) + turn, turn);
    hue_ = static_cast<float>(ColorWheelGeometry::HueFromFraction(wrapped / turn));
    sat_ = static_cast<float>(std::clamp(sat_ + saturation, double{0}, double{1}));
    val_ = static_cast<float>(std::clamp(val_ + value, double{0}, double{1}));
    RegenerateSvCache();
    UpdateCurrentColor();
}

ColorWheelGeometry::Layout ColorWheelWidget::ShapeLayout() const noexcept {
    return ColorWheelGeometry::ComputeLayout(QSizeF(size()), shape_);
}

ColorWheelGeometry::Hsv ColorWheelWidget::CurrentHsv() const noexcept {
    return ColorWheelGeometry::Hsv{hue_, sat_, val_};
}

ColorWheelDragTarget ColorWheelWidget::HitTest(const QPointF& pos) const noexcept {
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    if (ColorWheelGeometry::HasHueRing(shape_)) {
        const double distance = Distance(pos, layout.center);
        if (distance >= layout.ring_inner - kRingGrabSlackPx && distance <= layout.ring_outer + kRingGrabSlackPx) {
            return ColorWheelDragTarget::HueRing;
        }
    }
    const double slack = kAreaGrabSlackPx;
    if (ColorWheelGeometry::HasSideBar(shape_) && layout.side_bar.adjusted(-slack, -slack, slack, slack).contains(pos)) {
        return ColorWheelDragTarget::SideBar;
    }

    switch (shape_) {
        case ColorWheelShape::RingSquare:
        case ColorWheelShape::Square:
            if (layout.sv_rect.adjusted(-slack, -slack, slack, slack).contains(pos)) {
                return ColorWheelDragTarget::SvSquare;
            }
            break;
        case ColorWheelShape::Triangle:
            if (Distance(ColorWheelGeometry::ClampToTriangle(layout.triangle, pos), pos) <= slack) {
                return ColorWheelDragTarget::Triangle;
            }
            break;
        case ColorWheelShape::Disc:
            if (Distance(pos, layout.disc_center) <= layout.disc_radius + slack) {
                return ColorWheelDragTarget::Disc;
            }
            break;
    }
    return ColorWheelDragTarget::None;
}

void ColorWheelWidget::UpdateFromMouse(const QPointF& pos) {
    switch (drag_target_) {
        case ColorWheelDragTarget::None:
            break;
        case ColorWheelDragTarget::HueRing:
            UpdateHueFromMouse(pos);
            break;
        case ColorWheelDragTarget::SvSquare:
            UpdateSvFromMouse(pos);
            break;
        case ColorWheelDragTarget::Triangle:
            UpdateTriangleFromMouse(pos);
            break;
        case ColorWheelDragTarget::Disc:
            UpdateDiscFromMouse(pos);
            break;
        case ColorWheelDragTarget::SideBar:
            UpdateSideBarFromMouse(pos);
            break;
    }
}

void ColorWheelWidget::UpdateTriangleFromMouse(const QPointF& pos) {
    double sat = sat_;
    double val = val_;
    ColorWheelGeometry::TriangleSatVal(ShapeLayout().triangle, pos, sat_, sat, val);
    sat_ = static_cast<float>(sat);
    val_ = static_cast<float>(val);
    UpdateCurrentColor();
}

void ColorWheelWidget::UpdateDiscFromMouse(const QPointF& pos) {
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    double hue = hue_;
    double sat = sat_;
    ColorWheelGeometry::DiscHueSat(layout.disc_center, layout.disc_radius, pos, hue_, hue, sat);
    hue_ = static_cast<float>(hue);
    sat_ = static_cast<float>(sat);
    UpdateCurrentColor();
}

void ColorWheelWidget::UpdateSideBarFromMouse(const QPointF& pos) {
    const double fraction = ColorWheelGeometry::BarFraction(ShapeLayout().side_bar, pos);
    if (shape_ == ColorWheelShape::Square) {
        hue_ = static_cast<float>(ColorWheelGeometry::HueFromFraction(fraction));
        RegenerateSvCache();
    } else {
        val_ = static_cast<float>(1 - fraction);
    }
    UpdateCurrentColor();
}

} // namespace Draw
