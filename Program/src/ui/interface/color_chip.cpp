#include "color_chip.hpp"

#include "../color/color_wheel_widget.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include <QPainter>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kChipHeightPx = 40;
constexpr double kDiscPx = 26;
constexpr double kRingPx = 2;
constexpr int kBackRadiusPx = 8;
constexpr QSize kWheelSize(240, 270);
constexpr int kPopupPaddingPx = 8;
constexpr int kPopupGapPx = 6;

// A roda da janelinha mudou: a do painel Cor faz igual, e dela a cor segue para o programa.
void Mirror(const ColorWheelWidget& from, ColorWheelWidget& to, Color32 color) {
    if (from.IsSecondaryActive() != to.IsSecondaryActive()) {
        to.SwapColors();
    }
    if (from.IsTransparentActive()) {
        if (!to.IsTransparentActive()) {
            to.ToggleTransparent();
        }
        return;
    }
    emit to.colorChanged(color);
}

void CopyState(const ColorWheelWidget& from, ColorWheelWidget& to) {
    to.SetShape(from.Shape());
    to.SetLoupeEnabled(from.LoupeEnabled());
    to.SetPaletteColors(from.PrimaryColor(), from.SecondaryColor(), false);
    if (from.IsSecondaryActive()) {
        to.SwapColors();
    }
    to.SetGrayscale(from.IsGrayscale());
    if (from.IsTransparentActive()) {
        to.ToggleTransparent();
    }
}

} // namespace

ColorChip::ColorChip(ColorWheelWidget& wheel, QWidget* parent) : QAbstractButton(parent), wheel_(wheel) {
    setObjectName(QStringLiteral("zoneColorChip"));
    setFocusPolicy(Qt::NoFocus);   // o teclado continua no desenho
    setToolTip(UiText::tr("Cor em uso. Clique para trocar"));
    setAccessibleName(toolTip());
    connect(this, &QAbstractButton::clicked, this, &ColorChip::OpenWheel);
}

QSize ColorChip::sizeHint() const {
    return {kChipHeightPx, kChipHeightPx};
}

void ColorChip::enterEvent(QEnterEvent* event) {
    QAbstractButton::enterEvent(event);
    update();
}

void ColorChip::leaveEvent(QEvent* event) {
    QAbstractButton::leaveEvent(event);
    update();
}

void ColorChip::OpenWheel() {
    popup_ = new QFrame(window(), Qt::Popup);
    popup_->setObjectName(QStringLiteral("colorChipPopup"));
    popup_->setAttribute(Qt::WA_DeleteOnClose);
    popup_->setAttribute(Qt::WA_NoMouseReplay);   // o clique que fecha não reabre pela bolinha embaixo dele
    const auto& c = Theme::Active().colors;
    popup_->setStyleSheet(QStringLiteral("#colorChipPopup { background: %1; border: 1px solid %2; }")
                              .arg(c.surface.window, c.border.standard));
    auto* column = new QVBoxLayout(popup_);
    column->setContentsMargins(kPopupPaddingPx, kPopupPaddingPx, kPopupPaddingPx, kPopupPaddingPx);
    auto* mine = new ColorWheelWidget(popup_);
    mine->setFixedSize(kWheelSize);
    column->addWidget(mine);
    CopyState(wheel_, *mine);
    connect(mine, &ColorWheelWidget::colorChanged, this, [this, mine](Color32 color) { Mirror(*mine, wheel_, color); });
    connect(mine, &ColorWheelWidget::shapeChanged, &wheel_, &ColorWheelWidget::SetShape);
    connect(mine, &ColorWheelWidget::loupeEnabledChanged, &wheel_, &ColorWheelWidget::SetLoupeEnabled);
    connect(popup_, &QObject::destroyed, this, qOverload<>(&QWidget::update));

    popup_->adjustSize();
    // Ao lado da barra, para dentro da janela, com o pé na altura da bolinha.
    const QPoint at = mapTo(window(), QPoint(0, 0));
    const bool room_right = at.x() + width() + kPopupGapPx + popup_->width() <= window()->width();
    const int x = room_right ? at.x() + width() + kPopupGapPx : std::max(0, at.x() - kPopupGapPx - popup_->width());
    const int y = std::max(0, at.y() + height() - popup_->height());
    popup_->move(window()->mapToGlobal(QPoint(x, y)));
    popup_->show();
    update();
}

void ColorChip::paintEvent(QPaintEvent*) {
    const auto& c = Theme::Active().colors;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    if (popup_ || underMouse()) {
        painter.setBrush(QColor(popup_ ? c.brand.primary_soft_bg : c.surface.control_hover));
        painter.drawRoundedRect(rect(), kBackRadiusPx, kBackRadiusPx);
    }
    QRectF disc(0, 0, kDiscPx, kDiscPx);
    disc.moveCenter(QRectF(rect()).center());
    const Color32 color = wheel_.CurrentColor();
    if (color.a == 0) {
        painter.setBrush(Qt::white);   // transparente: o xadrez de sempre
        painter.drawEllipse(disc);
        painter.setBrush(QBrush(Qt::gray, Qt::Dense4Pattern));
    } else {
        painter.setBrush(QColor(color.r, color.g, color.b));
    }
    painter.setPen(QPen(QColor(c.text.secondary), kRingPx));   // preto no tema escuro e branco no claro não somem
    painter.drawEllipse(disc);
}

} // namespace Draw::Zones
