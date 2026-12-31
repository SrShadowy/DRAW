// O painel de ferramentas nas interfaces por zonas. A janela encaixada não liga nada disto.

#include "brush_size_strip.hpp"
#include "stabilizer_phrase.hpp"
#include "tool_panel_page.hpp"
#include "tool_panel_widget.hpp"
#include <QComboBox>
#include <QLabel>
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
    AddStabilizerPhrase();
    // Os tamanhos já estão no Básico, com a ponta do pincel; o espaço da grade fica para os vizinhos.
    Page(ToolPanelPart::Stabilizer)->findChild<QWidget*>(QStringLiteral("sizePresets"))->hide();
}

void ToolPanelWidget::LeaveCleanLook() {
    brush_palette_->LeaveStrokeLook();
    auto* sizes = brush_basic_box_->findChild<BrushSizeStrip*>();
    std::erase_if(tool_panel_rows_, [sizes](const auto& row) { return row.second == sizes; });
    delete sizes;
    const ToolPanelPage* stabilizer = Page(ToolPanelPart::Stabilizer);
    delete stabilizer->findChild<QLabel*>(QStringLiteral("stabilizerPhrase"));
    stabilizer->findChild<QWidget*>(QStringLiteral("sizePresets"))->show();
}

// Embaixo da lista de níveis.
void ToolPanelWidget::AddStabilizerPhrase() {
    auto* phrase = new QLabel(this);
    phrase->setObjectName(QStringLiteral("stabilizerPhrase"));
    phrase->setWordWrap(true);
    const auto show = [phrase](int level) { phrase->setText(StabilizerPhrase(static_cast<StabilizerLevel>(level))); };
    connect(combo_stabilizer_, &QComboBox::currentIndexChanged, phrase, show);
    show(combo_stabilizer_->currentIndex());
    Page(ToolPanelPart::Stabilizer)->ContentLayout()->insertWidget(1, phrase);
}

} // namespace Draw
