// A lista de camadas não sai do lugar quando uma camada longe da ativa muda (ocultar, recolher pasta);
// camada ativa nova continua aparecendo.
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include <QApplication>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <cassert>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int kLayers = 30;

struct Rig {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(64, 64, 300.0);
    std::unique_ptr<LayerPanelWidget> panel;

    Rig() {
        while (canvas->LayerCount() < kLayers) {
            canvas->AddLayer("Camada");
        }
        canvas->SetActiveLayerIndex(kLayers - 1);   // a do topo da lista
        panel = std::make_unique<LayerPanelWidget>(canvas);
        panel->resize(300, 500);
        panel->show();
        QApplication::processEvents();
        // Ao abrir, o Qt pode deixar a barra com uma linha a mais que a lista (depende da altura da
        // fonte) e só acertar no próximo cálculo.
        List().doItemsLayout();
    }
    QListWidget& List() { return *panel->GetListLayers(); }
    QScrollBar& Bar() { return *List().verticalScrollBar(); }
    bool ActiveInView() {
        return List().viewport()->rect().contains(List().visualItemRect(List().currentItem()));
    }
    // Clica no olho da linha `row`.
    void ClickEye(int row) {
        auto* widget = List().itemWidget(List().item(row));
        QPushButton* eye = nullptr;
        for (auto* button : widget->findChildren<QPushButton*>()) {
            if (button->toolTip().contains("Visib", Qt::CaseInsensitive) ||
                button->toolTip().contains("Ocultar", Qt::CaseInsensitive)) {
                eye = button;
            }
        }
        assert(eye);
        eye->click();
        QApplication::processEvents();
    }
};

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    std::cout << "[1] ocultar a de baixo com a ativa no topo: o scroll fica onde estava" << std::endl;
    Rig r;
    assert(r.Bar().maximum() > 0 && r.ActiveInView());
    for (const int value : {r.Bar().maximum(), r.Bar().maximum() / 2 + 1}) {
        r.Bar().setValue(value);
        assert(!r.ActiveInView());
        const int bottom_row = r.List().count() - 1;
        const bool visible = r.canvas->GetLayer(0)->IsVisible();
        r.ClickEye(bottom_row);
        assert(r.canvas->GetLayer(0)->IsVisible() != visible);
        assert(r.Bar().value() == value && r.canvas->ActiveLayerIndex() == kLayers - 1);
    }

    std::cout << "[2] a camada ativa mudou: a lista vai até ela" << std::endl;
    r.Bar().setValue(r.Bar().maximum());
    r.canvas->AddLayer("Nova");
    r.canvas->SetActiveLayerIndex(r.canvas->LayerCount() - 1);
    r.panel->RefreshList();
    QApplication::processEvents();
    assert(r.ActiveInView());

    std::cout << "[3] a ativa estava à vista e saiu do lugar: continua à vista" << std::endl;
    r.canvas->MoveLayer(r.canvas->ActiveLayerIndex(), 0);
    r.panel->RefreshList();
    QApplication::processEvents();
    assert(r.canvas->ActiveLayerIndex() == 0 && r.ActiveInView());
    std::cout << "LayerListScroll: todos os testes passaram." << std::endl;
    return 0;
}
