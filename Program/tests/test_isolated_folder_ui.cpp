// Pasta isolada no painel de camadas: "Passar através" só aparece para pasta, escolher um modo isola,
// e cada escolha é um passo de desfazer.
#include "../src/core/history/history_manager.hpp"
#include "../src/ui/layers/layer_property_bar.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"

#include <QApplication>
#include <QComboBox>
#include <cassert>
#include <iostream>
#include <memory>

using namespace Draw;

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    auto canvas = std::make_shared<Canvas>(64, 64, 300.0);
    Layer* folder = canvas->AddFolder("Pasta").get();
    HistoryManager history;
    LayerPanelWidget panel(canvas);
    panel.SetHistoryManager(&history);
    auto* combo = panel.findChild<QComboBox*>("comboLayerBlend");
    assert(combo);
    assert(combo->findData(static_cast<int>(kLastBlendMode)) == combo->count() - 1);   // todo modo tem nome
    const auto choose = [combo](int mode) { combo->setCurrentIndex(combo->findData(mode)); };
    const auto activate = [&](size_t index) {
        canvas->SetActiveLayerIndex(index);
        panel.RefreshList();
    };

    std::cout << "[1] a opção só existe para pasta\n";
    activate(0);
    assert(combo->findData(LayerPropertyBar::kPassThroughFolder) < 0);
    choose(static_cast<int>(BlendMode::Multiply));
    assert(canvas->GetLayer(0)->Mode() == BlendMode::Multiply);
    activate(1);
    assert(combo->currentData().toInt() == LayerPropertyBar::kPassThroughFolder);
    assert(combo->currentText() == "Passar através");

    std::cout << "[2] escolher um modo isola; Normal também\n";
    choose(static_cast<int>(BlendMode::Normal));
    assert(folder->IsolatesContent() && folder->Mode() == BlendMode::Normal);
    choose(static_cast<int>(BlendMode::Screen));
    assert(folder->IsolatesContent() && folder->Mode() == BlendMode::Screen);
    choose(LayerPropertyBar::kPassThroughFolder);
    assert(!folder->IsolatesContent());

    std::cout << "[3] desfazer passo a passo\n";
    assert(history.Undo(*canvas) && folder->IsolatesContent() && folder->Mode() == BlendMode::Screen);
    assert(history.Undo(*canvas) && folder->IsolatesContent() && folder->Mode() == BlendMode::Normal);
    assert(history.Undo(*canvas) && !folder->IsolatesContent());
    activate(1);
    assert(combo->currentData().toInt() == LayerPropertyBar::kPassThroughFolder);
    std::cout << "IsolatedFolderUi: todos os testes passaram.\n";
    return 0;
}
