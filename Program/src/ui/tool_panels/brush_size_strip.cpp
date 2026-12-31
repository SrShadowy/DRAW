#include "brush_size_strip.hpp"

#include "../brush/brush_sample.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "size_presets.hpp"
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <array>
#include <cmath>

namespace Draw {

namespace {

struct ReadySize {
    double px;
    double tip_px;   // só a ordem de grandeza: 150 px de verdade não cabem no botão
};
constexpr std::array<ReadySize, 6> kSizes{{{5, 4}, {10, 7}, {20, 11}, {40, 16}, {80, 22}, {150, 28}}};
constexpr int kHeightPx = 54;
constexpr int kTipAreaPx = 34;
constexpr int kTipWaitMs = 60;
constexpr int kLabelBottomPx = 3;
constexpr double kSameSizePx = 0.05;

} // namespace

BrushSizeStrip::BrushSizeStrip(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("brushSizeStrip"));
    setFixedHeight(kHeightPx);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setToolTip(UiText::tr("Tamanhos prontos, em pixels"));
    tip_wait_.setSingleShot(true);
    tip_wait_.setInterval(kTipWaitMs);
    connect(&tip_wait_, &QTimer::timeout, this, &BrushSizeStrip::DrawTips);
    LiveTheme::OnChange(*this, [this]() { tip_wait_.start(); });   // a tinta é a cor do texto
}

int BrushSizeStrip::Count() const {
    return static_cast<int>(kSizes.size());
}

double BrushSizeStrip::SizeAt(int index) const {
    return kSizes[static_cast<size_t>(index)].px;
}

int BrushSizeStrip::CurrentIndex() const {
    for (int i = 0; i < Count(); ++i) {
        if (std::abs(SizeAt(i) - current_px_) < kSameSizePx) {
            return i;
        }
    }
    return -1;
}

QRect BrushSizeStrip::ButtonRect(int index) const {
    const int columns = Count() + 1;
    const int left = width() * index / columns;
    return {left, 0, width() * (index + 1) / columns - left, height()};
}

int BrushSizeStrip::IndexAt(const QPoint& pos) const {
    for (int i = 0; i <= Count(); ++i) {
        if (ButtonRect(i).contains(pos)) {
            return i;
        }
    }
    return -1;
}

void BrushSizeStrip::SetParams(const BrushParams& params) {
    params_ = params;
    current_px_ = params.size;
    if (!tip_wait_.isActive()) {
        tip_wait_.start();
    }
    update();
}

void BrushSizeStrip::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    tip_wait_.start();
}

void BrushSizeStrip::DrawTips() {
    if (!isVisible()) {
        return;   // desenha ao aparecer
    }
    const QColor ink(Theme::Active().colors.text.primary);
    tips_.clear();
    for (const ReadySize& size : kSizes) {
        tips_ << BrushTipSample(params_, size.tip_px, ink, devicePixelRatioF());
    }
    update();
}

void BrushSizeStrip::SetHovered(int index) {
    if (hovered_ != index) {
        hovered_ = index;
        update();
    }
}

void BrushSizeStrip::paintEvent(QPaintEvent*) {
    const ThemeSpec& spec = Theme::Active();
    const auto& c = spec.colors;
    const double radius = spec.metrics.shape.radius_lg_px;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int current = CurrentIndex();
    for (int i = 0; i < Count(); ++i) {
        const QRect button = ButtonRect(i);
        p.setPen(Qt::NoPen);
        if (i == current || i == hovered_) {
            p.setBrush(QColor(i == current ? c.brand.primary_soft_bg : c.surface.control));
            p.drawRoundedRect(button, radius, radius);
        }
        const QColor ink(i == current ? c.brand.primary_soft_text : c.text.primary);
        const QPointF middle(button.center().x() + 0.5, kTipAreaPx / 2.0);
        const QPixmap tip = TipAt(i);
        if (tip.isNull()) {
            const double radius_px = kSizes[static_cast<size_t>(i)].tip_px / 2;
            p.setBrush(ink);
            p.drawEllipse(middle, radius_px, radius_px);
        } else {
            const QSizeF side = tip.deviceIndependentSize();
            p.drawPixmap(middle - QPointF(side.width() / 2, side.height() / 2), tip);
        }
        p.setPen(ink);
        p.drawText(button.adjusted(0, kTipAreaPx - kLabelBottomPx, 0, -kLabelBottomPx), Qt::AlignCenter,
                   QString::number(SizeAt(i)));
    }
    const QRect more = ButtonRect(Count());
    if (hovered_ == Count()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(c.surface.control));
        p.drawRoundedRect(more, radius, radius);
    }
    p.setPen(QColor(c.text.primary));
    p.drawText(more, Qt::AlignCenter, QStringLiteral("…"));
}

void BrushSizeStrip::mousePressEvent(QMouseEvent* event) {
    const int index = IndexAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && index >= 0) {
        if (index == Count()) {
            OfferAllSizes();
        } else {
            emit sizePicked(SizeAt(index));
        }
    }
}

void BrushSizeStrip::OfferAllSizes() {
    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (const double px : kSizePresetsPx) {
        QAction* action = menu->addAction(QStringLiteral("%1 px").arg(px, 0, 'f', 0));
        action->setCheckable(true);
        action->setChecked(std::abs(px - current_px_) < kSameSizePx);
        connect(action, &QAction::triggered, this, [this, px]() { emit sizePicked(px); });
    }
    menu->popup(mapToGlobal(ButtonRect(Count()).bottomLeft()));
}

void BrushSizeStrip::mouseMoveEvent(QMouseEvent* event) {
    SetHovered(IndexAt(event->position().toPoint()));
}

void BrushSizeStrip::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    SetHovered(-1);
}

} // namespace Draw
