// O painel de ferramentas nas interfaces por zonas. A janela encaixada não liga nada disto.

#include "brush_size_strip.hpp"
#include "tool_panel_widget.hpp"
#include <QVBoxLayout>

namespace Draw {

void ToolPanelWidget::UseCleanLook() {
    brush_palette_->UseStrokeLook([this](const BrushCellWidget::Content& brush) { return StrokeParamsOf(brush); });
    auto* sizes = new BrushSizeStrip(brush_basic_box_);
    sizes->SetParams(params_);
    static_cast<QVBoxLayout*>(brush_basic_box_->layout())->insertWidget(0, sizes);
    connect(sizes, &BrushSizeStrip::sizePicked, this, &ToolPanelWidget::OnSizePresetClicked);
    connect(this, &ToolPanelWidget::paramsChanged, sizes, &BrushSizeStrip::SetParams);
    // Pincel que esconde o tamanho esconde os prontos junto.
    tool_panel_rows_.push_back({BrushParamId::Size, sizes});
    sizes->setVisible(IsToolPanelRowVisible(BrushParamId::Size));
}

} // namespace Draw
