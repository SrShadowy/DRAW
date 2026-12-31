#include "brush_chip.hpp"

#include "../brush/brush_cell_widget.hpp"
#include "../brush/brush_palette_widget.hpp"
#include "../brush/brush_sample.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "brush_picker.hpp"
#include "piece_icons.hpp"
#include <QEvent>
#include <QPainter>

namespace Draw::Zones {

namespace {

constexpr QSize kChipSize(204, 42);
constexpr QSize kToolChipSize(158, 42);   // sem traço para mostrar: o lugar é das opções da ferramenta
constexpr QSize kSampleSize(66, 28);
constexpr int kToolIconPx = 22;
constexpr int kPaddingPx = 8;
constexpr int kRadiusPx = 8;
constexpr int kArrowPx = 14;
constexpr int kRefreshMs = 60;

} // namespace

BrushChip::BrushChip(ToolPanelWidget& panel, QWidget* parent) : QToolButton(parent), panel_(panel) {
    setObjectName(QStringLiteral("zoneBrushChip"));
    setAutoRaise(true);            // repinta quando o ponteiro entra e sai
    setFocusPolicy(Qt::NoFocus);   // o teclado continua no desenho
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setToolTip(UiText::tr("Trocar de pincel ou ajustar o que está em uso"));
    refresh_.setSingleShot(true);
    refresh_.setInterval(kRefreshMs);
    connect(&refresh_, &QTimer::timeout, this, &BrushChip::Refresh);
    const auto later = [this]() { refresh_.start(); };
    connect(&panel, &ToolPanelWidget::paramsChanged, this, later);
    connect(&panel, &ToolPanelWidget::toolChanged, this, &BrushChip::FollowTool);
    BrushPaletteWidget& palette = panel.BrushPalette();
    connect(&palette, &BrushPaletteWidget::selectionChanged, this, later);
    connect(&palette, &BrushPaletteWidget::brushPresetModified, this, later);
    connect(this, &QToolButton::clicked, this, [this]() { OpenPicker(*this); });
}

QSize BrushChip::sizeHint() const {
    return paints_ ? kChipSize : kToolChipSize;
}

QSize BrushChip::minimumSizeHint() const {
    return sizeHint();
}

// Na hora, e não no próximo refresco: a barra vai se arrumar com esta largura.
void BrushChip::FollowTool() {
    paints_ = panel_.StrokeParamsOf(panel_.BrushPalette().ActiveBrush()).has_value();
    updateGeometry();
    Refresh();
}

void BrushChip::showEvent(QShowEvent* event) {
    QToolButton::showEvent(event);
    Refresh();
}

void BrushChip::changeEvent(QEvent* event) {
    QToolButton::changeEvent(event);
    if (event->type() == QEvent::StyleChange && ink_ != QColor(Theme::Active().colors.text.primary)) {
        Refresh();   // na hora: o traço está na cor do texto do tema
    }
}

void BrushChip::Refresh() {
    if (!isVisible()) {
        return;   // guardado: refaz quando voltar a aparecer
    }
    const BrushCellWidget::Content brush = panel_.BrushPalette().ActiveBrush();
    name_ = brush.display_name;
    icon_ = brush.icon;
    setAccessibleName(UiText::tr("Pincel em uso: %1").arg(name_));
    const QColor soft(Theme::Active().colors.text.secondary);
    arrow_ = PieceIcon(QStringLiteral("abrir"), soft, kArrowPx);
    ink_ = QColor(Theme::Active().colors.text.primary);
    paints_ = panel_.StrokeParamsOf(brush).has_value();
    sample_ = paints_ ? BrushSample(panel_.CurrentParams(), kSampleSize, ink_,
                                   devicePixelRatioF())
                     : QPixmap();
    update();
}

void BrushChip::OpenPicker(const QWidget& anchor) {
    if (picker_) {
        picker_->close();
        return;
    }
    picker_ = new BrushPicker(panel_, window());
    connect(picker_, &BrushPicker::advancedRequested, this, &BrushChip::advancedRequested);
    connect(picker_, &QObject::destroyed, this, qOverload<>(&QWidget::update));
    picker_->OpenUnder(anchor);
    update();
}

void BrushChip::paintEvent(QPaintEvent*) {
    const auto& c = Theme::Active().colors;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const bool lit = picker_ || underMouse();
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(lit ? c.brand.primary_soft_bg : c.surface.control));
    painter.drawRoundedRect(rect(), kRadiusPx, kRadiusPx);
    int x = kPaddingPx;
    if (sample_.isNull()) {
        icon_.paint(&painter, QRect(x, (height() - kToolIconPx) / 2, kToolIconPx, kToolIconPx));
        x += kToolIconPx + kPaddingPx;
    } else {
        painter.drawPixmap(QPoint(x, (height() - kSampleSize.height()) / 2), sample_);
        x += kSampleSize.width() + kPaddingPx;
    }
    const int text_width = width() - x - kArrowPx - 2 * kPaddingPx;
    const int half = height() / 2;
    QFont strong = font();
    strong.setBold(true);
    painter.setFont(strong);
    painter.setPen(QColor(lit ? c.brand.primary_soft_text : c.text.primary));
    painter.drawText(QRect(x, 0, text_width, half), Qt::AlignLeft | Qt::AlignBottom,
                     QFontMetrics(strong).elidedText(name_, Qt::ElideRight, text_width));
    painter.setFont(font());
    painter.setPen(QColor(c.text.secondary));
    painter.drawText(QRect(x, half, text_width, half), Qt::AlignLeft | Qt::AlignTop,
                     fontMetrics().elidedText(paints_ ? UiText::tr("Trocar ou ajustar") : UiText::tr("Ver pincéis"), Qt::ElideRight, text_width));
    arrow_.paint(&painter, QRect(width() - kPaddingPx - kArrowPx, (height() - kArrowPx) / 2, kArrowPx, kArrowPx));
}

} // namespace Draw::Zones
