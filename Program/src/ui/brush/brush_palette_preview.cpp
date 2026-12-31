// F40c — prévia do pincel embaixo da grade: carimbo, traço e parâmetros, desenhados pelo motor de
// verdade. Separado de brush_palette_widget.cpp para manter os arquivos no teto.
#include "brush_palette_widget.hpp"
#include "brush_stroke_thumbnail.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/ui_text.hpp"

#include <QMenu>
#include <QVBoxLayout>
#include <cmath>

namespace Draw {

namespace {

constexpr double kPercent = 100;
constexpr double kFineSizePx = 10;   // abaixo disso o tamanho aparece com uma casa, como no slider

QString Percent(double ratio) {
    return QString::number(std::lround(ratio * kPercent)) + QStringLiteral("%");
}

QString DescribeParams(const BrushParams& params) {
    return UiText::tr("%1 px · Densidade %2 · Dureza %3")
        .arg(QString::number(params.size, 'f', params.size < kFineSizePx ? 1 : 0), Percent(params.density),
             Percent(params.hardness));
}

} // namespace

void BrushPaletteWidget::SetupPreview(QVBoxLayout* layout) {
    preview_ = new BrushStrokeThumbnail(this);
    preview_->setObjectName(QStringLiteral("brushPalettePreview"));
    preview_->SetCompact();
    preview_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(preview_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu(this);
        menu.setStyleSheet(ThemeProject::ToolPanelTheme::ContextMenuStyle());
        menu.addAction(UiText::tr("Ocultar Prévia do Pincel"), this, [this]() { SetPreviewShown(false); });
        menu.exec(preview_->mapToGlobal(pos));
    });
    layout->addWidget(preview_);
    UpdatePreview();
}

void BrushPaletteWidget::SetPreviewParams(const BrushParams& params) {
    preview_params_ = params;
    UpdatePreview();
    AskActiveStroke();
}

void BrushPaletteWidget::SetPreviewAvailable(bool available) {
    preview_available_ = available;
    UpdatePreview();
}

void BrushPaletteWidget::SetPreviewShown(bool shown) {
    if (preview_shown_ == shown) {
        return;
    }
    preview_shown_ = shown;
    UpdatePreview();
    emit previewShownChanged(shown);
}

void BrushPaletteWidget::OnPresetHovered(int preset_idx) {
    hovered_preset_ = preset_idx;
    UpdatePreview();
}

void BrushPaletteWidget::UpdatePreview() {
    // Com o traço em cada célula, a prévia só repetiria o do pincel em uso.
    const bool shown = preview_shown_ && preview_available_ && !stroke_params_of_;
    preview_->setVisible(shown);
    if (!shown) {
        return;
    }
    BrushParams params = preview_params_;
    const BrushPreset* hovered =
        hovered_preset_ >= 0 && hovered_preset_ != active_preset_idx_
            ? BrushManager::Instance().GetPreset(static_cast<size_t>(hovered_preset_))
            : nullptr;
    if (hovered) {
        params = params_of_ ? params_of_(*hovered) : hovered->params;
    }
    preview_->SetParams(params);
    preview_->SetCaption(DescribeParams(params));
    preview_->setToolTip(DescribeParams(params));
}

} // namespace Draw
