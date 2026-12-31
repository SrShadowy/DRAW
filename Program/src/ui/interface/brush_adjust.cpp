#include "brush_adjust.hpp"

#include "../brush/brush_sample.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "small_pieces.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace Draw::Zones {

namespace {

constexpr QSize kSampleSize(280, 56);
constexpr int kSampleBoxHeightPx = 72;
constexpr int kSpacingPx = 8;
constexpr int kSideMarginPx = 6;   // o mesmo recuo do deslizante repetido
constexpr int kRefreshMs = 60;

// O que cada ponta do deslizante quer dizer, em palavras.
struct Ends {
    QString low;
    QString high;
};

void AddSlider(QVBoxLayout& column, QWidget* slider, const Ends& ends) {
    slider->setMinimumWidth(0);
    slider->setMaximumWidth(QWIDGETSIZE_MAX);   // na janelinha ele ocupa a largura toda
    auto* row = new QHBoxLayout();
    row->setContentsMargins(kSideMarginPx, 0, kSideMarginPx, 0);
    auto* low = new QLabel(ends.low, slider->parentWidget());
    auto* high = new QLabel(ends.high, slider->parentWidget());
    for (QLabel* label : {low, high}) {
        label->setObjectName(QStringLiteral("brushAdjustHint"));
    }
    row->addWidget(low);
    row->addStretch(1);
    row->addWidget(high);
    column.addWidget(slider);
    column.addLayout(row);
}

} // namespace

BrushAdjust::BrushAdjust(ToolPanelWidget& panel, QWidget* parent) : QWidget(parent), panel_(panel) {
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(kSpacingPx);
    sample_ = new QLabel(this);
    sample_->setObjectName(QStringLiteral("brushAdjustSample"));
    sample_->setAlignment(Qt::AlignCenter);
    sample_->setFixedHeight(kSampleBoxHeightPx);
    column->addWidget(sample_);
    // Pincel que esconde um ajuste no painel esconde aqui também.
    if (panel.IsToolPanelRowVisible(BrushParamId::MinSize)) {
        AddSlider(*column, MakeSliderMirror(UiText::tr("Tamanho mínimo (%)"), *panel.MinSizeSlider(), *panel.MinSizeValue(), this),
                  {UiText::tr("afina bem"), UiText::tr("sempre igual")});
    }
    if (panel.IsToolPanelRowVisible(BrushParamId::Hardness)) {
        AddSlider(*column, MakeSliderMirror(UiText::tr("Dureza da borda (%)"), *panel.HardnessSlider(), *panel.HardnessValue(), this),
                  {UiText::tr("macia"), UiText::tr("nítida")});
    }
    refresh_.setSingleShot(true);
    refresh_.setInterval(kRefreshMs);
    connect(&refresh_, &QTimer::timeout, this, &BrushAdjust::DrawSample);
    connect(&panel, &ToolPanelWidget::paramsChanged, this, [this]() { refresh_.start(); });
    DrawSample();
}

void BrushAdjust::DrawSample() {
    const QColor ink(Theme::Active().colors.text.primary);
    sample_->setPixmap(BrushSample(panel_.CurrentParams(), kSampleSize, ink, devicePixelRatioF()));
}

} // namespace Draw::Zones
