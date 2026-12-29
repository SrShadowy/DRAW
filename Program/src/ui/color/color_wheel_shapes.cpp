// ColorWheelWidget — F43: formato do seletor (menu e botão do cabeçalho), em que parte do formato o
// ponteiro caiu e como cada parte vira matiz, saturação e valor. Separado de color_wheel_widget.cpp
// (teto G5).
#include "color_wheel_widget.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include <QActionGroup>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMenu>
#include <QToolButton>
#include <QToolTip>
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
    {ColorWheelShape::RingSquare, QT_TRANSLATE_NOOP("Draw::UiText", "Anel e quadrado")},
    {ColorWheelShape::Triangle, QT_TRANSLATE_NOOP("Draw::UiText", "Triângulo")},
    {ColorWheelShape::Disc, QT_TRANSLATE_NOOP("Draw::UiText", "Esfera cromática")},
    {ColorWheelShape::Square, QT_TRANSLATE_NOOP("Draw::UiText", "Quadrado")},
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
// Dica de cor: vale a até esta distância do ponto.
constexpr int kHintReachPx = 3;
constexpr double kPercent = 100;

[[nodiscard]] double Distance(const QPointF& a, const QPointF& b) noexcept {
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

} // namespace

void ColorWheelWidget::SetupShapeMenu() {
    shape_menu_ = new QMenu(this);
    auto* group = new QActionGroup(shape_menu_);
    group->setExclusive(true);
    for (const ShapeEntry& entry : kShapeEntries) {
        QAction* action = shape_menu_->addAction(UiText::tr(entry.label));
        action->setCheckable(true);
        action->setData(static_cast<int>(entry.shape));
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, shape = entry.shape]() {
            SetShape(shape);
        });
    }

    shape_menu_->addSeparator();
    loupe_action_ = shape_menu_->addAction(UiText::tr("Lupa ao escolher a cor"));
    loupe_action_->setCheckable(true);
    loupe_action_->setChecked(loupe_enabled_);
    connect(loupe_action_, &QAction::toggled, this, &ColorWheelWidget::SetLoupeEnabled);

    shape_button_ = new QToolButton(this);
    shape_button_->setIcon(UiIcons::Triangle(Qt::DownArrow, kShapeButtonIconPx));
    shape_button_->setAutoRaise(true);
    shape_button_->setFocusPolicy(Qt::NoFocus);
    shape_button_->setToolTip(UiText::tr("Formato do seletor de cor"));
    connect(shape_button_, &QToolButton::clicked, this, [this]() {
        shape_menu_->popup(shape_button_->mapToGlobal(QPoint(0, shape_button_->height())));
    });
    SyncShapeMenu();
}

void ColorWheelWidget::SyncShapeMenu() {
    for (QAction* action : shape_menu_->actions()) {
        if (action->data().isValid()) {   // a lupa e o separador não são formatos
            action->setChecked(action->data().toInt() == static_cast<int>(shape_));
        }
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
    HideLoupe();
    SyncShapeMenu();
    update();
    emit shapeChanged(shape_);
}

void ColorWheelWidget::StepColor(double hue_deg, double saturation, double value) {
    if (grayscale_) {
        if (value != 0) {   // na máscara só o tom conta, e ele parte do que a roda mostra
            val_ = static_cast<float>(std::clamp(GrayValue01() + value, double{0}, double{1}));
            UpdateCurrentColor();
        }
        return;
    }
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

ColorWheelGeometry::Hsv ColorWheelWidget::HsvAt(ColorWheelDragTarget target, const QPointF& pos) const noexcept {
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    if (grayscale_) {
        ColorWheelGeometry::Hsv gray{};
        gray.val = GrayValue01();
        switch (target) {
            case ColorWheelDragTarget::None:
                break;
            case ColorWheelDragTarget::HueRing: {
                const double fraction = (pos.y() - layout.wheel.top()) / layout.wheel.height();
                gray.val = double{1} - std::clamp(fraction, double{0}, double{1});
                break;
            }
            case ColorWheelDragTarget::SvSquare: {
                const QRectF& area = layout.sv_rect;
                gray.val = std::clamp(double{1} - (pos.y() - area.top()) / area.height(), double{0}, double{1});
                break;
            }
            case ColorWheelDragTarget::Triangle: {
                double sat = 0;
                ColorWheelGeometry::TriangleSatVal(layout.triangle, pos, 0, sat, gray.val);
                break;
            }
            case ColorWheelDragTarget::Disc: {
                double hue = 0;
                double sat = 0;
                ColorWheelGeometry::DiscHueSat(layout.disc_center, layout.disc_radius, pos, 0, hue, sat);
                gray.val = double{1} - sat;
                break;
            }
            case ColorWheelDragTarget::SideBar: {
                const double fraction = ColorWheelGeometry::BarFraction(layout.side_bar, pos);
                gray.val = double{1} - fraction;
                break;
            }
        }
        return gray;
    }
    ColorWheelGeometry::Hsv at = CurrentHsv();
    switch (target) {
        case ColorWheelDragTarget::None:
            break;
        case ColorWheelDragTarget::HueRing:
            at.hue_deg = ColorWheelGeometry::AngleDeg(layout.center, pos);
            break;
        case ColorWheelDragTarget::SvSquare: {
            const QRectF& area = layout.sv_rect;
            at.sat = std::clamp((pos.x() - area.left()) / area.width(), double{0}, double{1});
            at.val = std::clamp(1 - (pos.y() - area.top()) / area.height(), double{0}, double{1});
            break;
        }
        case ColorWheelDragTarget::Triangle:
            ColorWheelGeometry::TriangleSatVal(layout.triangle, pos, sat_, at.sat, at.val);
            break;
        case ColorWheelDragTarget::Disc:
            ColorWheelGeometry::DiscHueSat(layout.disc_center, layout.disc_radius, pos, hue_, at.hue_deg, at.sat);
            break;
        case ColorWheelDragTarget::SideBar: {
            const double fraction = ColorWheelGeometry::BarFraction(layout.side_bar, pos);
            if (shape_ == ColorWheelShape::Square) {
                at.hue_deg = ColorWheelGeometry::HueFromFraction(fraction);
            } else {
                at.val = 1 - fraction;
            }
            break;
        }
    }
    return at;
}

void ColorWheelWidget::UpdateFromMouse(const QPointF& pos) {
    if (drag_target_ == ColorWheelDragTarget::None) {
        return;
    }
    const ColorWheelGeometry::Hsv at = HsvAt(drag_target_, pos);
    if (!grayscale_) {   // em cinza a matiz de quem pinta fica guardada
        hue_ = static_cast<float>(at.hue_deg);
        sat_ = static_cast<float>(at.sat);
    }
    val_ = static_cast<float>(at.val);
    UpdateCurrentColor();
    if (!loupe_enabled_) {
        return;
    }
    if (!loupe_) {
        loupe_ = new ColorLoupe();
    }
    loupe_->ShowFor(*this, pos, color_before_drag_, CurrentColor());
}

QString ColorWheelWidget::ColorHintAt(const QPointF& pos) const {
    const ColorWheelDragTarget target = HitTest(pos);
    if (target == ColorWheelDragTarget::None) {
        return {};
    }
    const ColorWheelGeometry::Hsv at = HsvAt(target, pos);
    const QColor color = QColor::fromHsvF(static_cast<float>(at.hue_deg / ColorWheelGeometry::kFullTurnDeg),
                                          static_cast<float>(at.sat), static_cast<float>(at.val));
    return QStringLiteral("%1\nR %2  G %3  B %4\nH %5°  S %6%  V %7%")
        .arg(color.name().toUpper())
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(std::lround(at.hue_deg))
        .arg(std::lround(at.sat * kPercent))
        .arg(std::lround(at.val * kPercent));
}

bool ColorWheelWidget::event(QEvent* event) {
    if (event->type() != QEvent::ToolTip) {
        return QWidget::event(event);
    }
    const auto* help = static_cast<QHelpEvent*>(event);
    const QString hint = drag_target_ == ColorWheelDragTarget::None ? ColorHintAt(help->pos()) : QString();
    if (hint.isEmpty()) {
        QToolTip::hideText();
        event->ignore();
    } else {
        // Vale só em volta do ponto: andar com o ponteiro fecha a dica, que renasce com a outra cor.
        const QRect around(help->pos() - QPoint(kHintReachPx, kHintReachPx),
                           QSize(2 * kHintReachPx, 2 * kHintReachPx));
        QToolTip::showText(help->globalPos(), hint, this, around);
    }
    return true;
}

void ColorWheelWidget::hideEvent(QHideEvent* event) {
    HideLoupe();   // a janela pode continuar aberta sem a roda (outra aba do painel)
    QWidget::hideEvent(event);
}

void ColorWheelWidget::HideLoupe() {
    if (loupe_) {
        loupe_->hide();
    }
}

void ColorWheelWidget::SetLoupeEnabled(bool enabled) {
    loupe_action_->setChecked(enabled);
    if (enabled == loupe_enabled_) {
        return;
    }
    loupe_enabled_ = enabled;
    HideLoupe();
    emit loupeEnabledChanged(enabled);
}

} // namespace Draw
