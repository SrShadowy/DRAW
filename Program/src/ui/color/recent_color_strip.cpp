#include "recent_color_strip.hpp"

#include "../common/border_rect.hpp"
#include "../theme/theme.hpp"
#include "../workspace/user_settings_store.hpp"
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kSwatchPx = 24;
constexpr int kGapPx = 5;
constexpr int kMarginHPx = 6;
constexpr int kMarginVPx = 4;
constexpr double kRadiusPx = 6;

QColor ToQColor(Color32 color) {
    return QColor(color.r, color.g, color.b);
}

} // namespace

RecentColorStrip::RecentColorStrip(UserSettingsStore& store, QWidget* parent) : QWidget(parent), store_(store) {
    setObjectName(QStringLiteral("recentColorStrip"));
    setFixedHeight(kSwatchPx + 2 * kMarginVPx);   // vazia também: a roda não muda de tamanho na 1ª cor
    setMouseTracking(true);
    connect(&store_, &UserSettingsStore::paletteChanged, this, qOverload<>(&QWidget::update));
}

int RecentColorStrip::ShownCount() const {
    const int fit = std::max(0, (width() - 2 * kMarginHPx + kGapPx) / (kSwatchPx + kGapPx));
    return std::min(fit, static_cast<int>(store_.Settings().palette.recent_colors.size()));
}

QRect RecentColorStrip::SwatchRect(int index) const {
    return QRect(kMarginHPx + index * (kSwatchPx + kGapPx), kMarginVPx, kSwatchPx, kSwatchPx);
}

int RecentColorStrip::IndexAt(const QPoint& pos) const {
    for (int i = 0; i < ShownCount(); ++i) {
        if (SwatchRect(i).contains(pos)) {
            return i;
        }
    }
    return -1;
}

bool RecentColorStrip::event(QEvent* event) {
    if (event->type() != QEvent::ToolTip) {
        return QWidget::event(event);
    }
    const auto* help = static_cast<QHelpEvent*>(event);
    const int index = IndexAt(help->pos());
    if (index < 0) {
        QToolTip::hideText();
        return true;
    }
    const Color32 color = store_.Settings().palette.recent_colors[static_cast<size_t>(index)];
    QToolTip::showText(help->globalPos(), ToQColor(color).name().toUpper(), this, SwatchRect(index));
    return true;
}

void RecentColorStrip::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QColor(Theme::Active().colors.border.standard));   // o branco some no tema claro sem ela
    const auto& colors = store_.Settings().palette.recent_colors;
    for (int i = 0; i < ShownCount(); ++i) {
        painter.setBrush(ToQColor(colors[static_cast<size_t>(i)]));
        painter.drawRoundedRect(BorderRect(SwatchRect(i)), kRadiusPx, kRadiusPx);
    }
}

void RecentColorStrip::mousePressEvent(QMouseEvent* event) {
    const int index = IndexAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && index >= 0) {
        // Cópia: escolher põe a cor na frente e muda a lista.
        const Color32 color = store_.Settings().palette.recent_colors[static_cast<size_t>(index)];
        emit colorPicked(color);
    }
}

void RecentColorStrip::mouseMoveEvent(QMouseEvent* event) {
    setCursor(IndexAt(event->position().toPoint()) >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

} // namespace Draw
