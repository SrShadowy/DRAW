#include "../src/ui/layers/layer_selection_state.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/layers/layer_batch_actions.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/ui/layers/layer_list_widgets.hpp"
#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <algorithm>
#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

static void TestSingleAndCtrlToggle() {
    LayerSelectionState sel;
    sel.SelectSingle(1);
    assert(sel.Count() == 1);
    assert(sel.IsSelected(1));
    assert(sel.AnchorId() == 1);

    int active = sel.ToggleCtrl(3, 1);
    assert(active == 3);
    assert(sel.Count() == 2);
    assert(sel.IsSelected(1));
    assert(sel.IsSelected(3));
    assert(sel.AnchorId() == 3);

    active = sel.ToggleCtrl(5, active);
    assert(active == 5);
    assert(sel.Count() == 3);

    active = sel.ToggleCtrl(5, active);
    assert(!sel.IsSelected(5));
    assert(sel.Count() == 2);
    assert(sel.IsSelected(active));

    active = sel.ToggleCtrl(1, 3);
    assert(!sel.IsSelected(1));
    assert(sel.Count() == 1);
    assert(active == 3);

    active = sel.ToggleCtrl(3, active);
    assert(sel.Count() == 1);
    assert(sel.IsSelected(3));
    assert(active == 3);
}

static void TestShiftRange() {
    LayerSelectionState sel;
    std::vector<int> visible = {50, 40, 30, 20, 10};

    sel.SelectSingle(40);
    assert(sel.AnchorId() == 40);

    int active = sel.SelectRange(20, visible, 40, false);
    assert(active == 20);
    assert(sel.AnchorId() == 40);
    assert(sel.Count() == 3);
    assert(!sel.IsSelected(50));
    assert(sel.IsSelected(40));
    assert(sel.IsSelected(30));
    assert(sel.IsSelected(20));
    assert(!sel.IsSelected(10));

    active = sel.SelectRange(50, visible, 20, false);
    assert(active == 50);
    assert(sel.AnchorId() == 40);
    assert(sel.Count() == 2);
    assert(sel.IsSelected(50));
    assert(sel.IsSelected(40));
    assert(!sel.IsSelected(30));

    sel.SelectSingle(50);
    sel.ToggleCtrl(20, 50);
    active = sel.SelectRange(10, visible, 20, true);
    assert(active == 10);
    assert(sel.Count() == 3);
    assert(sel.IsSelected(50));
    assert(sel.IsSelected(20));
    assert(sel.IsSelected(10));
    assert(!sel.IsSelected(40));
}

static void TestPruneAndCanvasIdentity() {
    Canvas canvas(64, 64);
    auto l1 = canvas.ActiveLayer();
    auto l2 = canvas.AddLayer("L2");
    auto l3 = canvas.AddLayer("L3");
    auto l4 = canvas.AddLayer("L4");

    LayerSelectionState sel;
    sel.SelectSingle(l1->Id());
    sel.ToggleCtrl(l3->Id(), l1->Id());
    sel.ToggleCtrl(l4->Id(), l3->Id());

    assert(canvas.MoveLayer(0, 3) == Status::Success);
    auto indices = sel.SelectedIndicesAscending(canvas);
    assert(indices.size() == 3);
    assert(canvas.GetLayer(indices[0])->Id() == l3->Id());
    assert(canvas.GetLayer(indices[1])->Id() == l4->Id());
    assert(canvas.GetLayer(indices[2])->Id() == l1->Id());

    int l3_idx = canvas.FindLayerIndexById(l3->Id());
    assert(l3_idx >= 0);
    assert(canvas.RemoveLayer(static_cast<size_t>(l3_idx)) == Status::Success);

    sel.PruneMissing(canvas, l2->Id());
    assert(sel.Count() == 2);
    assert(!sel.IsSelected(l3->Id()));
    assert(sel.IsSelected(l1->Id()));
    assert(sel.IsSelected(l4->Id()));
}

static void TestLayerPanelIntegration() {
    auto canvas = std::make_shared<Canvas>(64, 64);
    auto l1 = canvas->GetLayer(0);
    auto l2 = canvas->AddLayer("L2");
    auto l3 = canvas->AddLayer("L3");
    auto l4 = canvas->AddLayer("L4");
    HistoryManager history;

    LayerPanelWidget panel(canvas);
    panel.SetHistoryManager(&history);

    // Ordem visual no painel é invertida (topo = índice 3 = L4, base = índice 0 = L1)
    auto vis = panel.VisibleLayerIdsInOrder();
    assert(vis.size() == 4);
    assert(vis[0] == l4->Id());
    assert(vis[3] == l1->Id());

    // Clique simples em L4 (idx 3), depois Shift+Clique em L2 (idx 1) -> seleciona L4, L3, L2
    panel.HandleLayerClick(3, Qt::NoModifier);
    panel.HandleLayerClick(1, Qt::ShiftModifier);
    assert(panel.SelectionState().Count() == 3);
    assert(panel.SelectionState().IsSelected(l4->Id()));
    assert(panel.SelectionState().IsSelected(l3->Id()));
    assert(panel.SelectionState().IsSelected(l2->Id()));
    assert(!panel.SelectionState().IsSelected(l1->Id()));

    // Ação em lote: alterar visibilidade e opacidade
    LayerBatchActions::ApplyVisibility(panel, *canvas, &history, l2.get(), false);
    assert(!l4->IsVisible() && !l3->IsVisible() && !l2->IsVisible());
    assert(l1->IsVisible());

    // Clique simples em L1 e Ctrl+Clique em L3 -> seleciona {L1, L3}
    panel.HandleLayerClick(0, Qt::NoModifier);
    panel.HandleLayerClick(2, Qt::ControlModifier);
    assert(panel.SelectionState().Count() == 2);
    assert(panel.SelectionState().IsSelected(l1->Id()));
    assert(panel.SelectionState().IsSelected(l3->Id()));

    // Exclusão em lote remove L1 e L3, mantendo L2 e L4
    panel.OnDeleteLayerClicked();
    assert(canvas->LayerCount() == 2);
    assert(canvas->FindLayerById(l1->Id()) == nullptr);
    assert(canvas->FindLayerById(l3->Id()) == nullptr);
    assert(canvas->FindLayerById(l2->Id()) != nullptr);
    assert(canvas->FindLayerById(l4->Id()) != nullptr);

    // Undo restaura L1 e L3
    assert(history.Undo(*canvas));
    assert(history.Undo(*canvas));
    assert(canvas->LayerCount() == 4);
}

// historyChanged sem mudança no que as linhas mostram (um traço) mantém os widgets e atualiza a
// miniatura; mudança visível (nome, camada ativa, camada nova) reconstrói.
static void TestHistoryChangeKeepsRows() {
    constexpr char kSurvivorMark[] = "_test_row_survivor";
    constexpr int kThumbnailTimeoutMs = 5000;

    auto canvas = std::make_shared<Canvas>(64, 64);
    auto l2 = canvas->AddLayer("L2");
    LayerPanelWidget panel(canvas);
    QListWidget* list = panel.GetListLayers();
    assert(list->count() == 2);

    auto row_of = [list](int r) {
        return dynamic_cast<LayerRowWidget*>(list->itemWidget(list->item(r)));
    };
    auto mark_rows = [&]() {
        for (int r = 0; r < list->count(); ++r) {
            row_of(r)->setProperty(kSurvivorMark, true);
        }
    };
    auto rows_survived = [&]() {
        for (int r = 0; r < list->count(); ++r) {
            if (!row_of(r)->property(kSurvivorMark).toBool()) {
                return false;
            }
        }
        return true;
    };

    int type_signals = 0;
    QObject::connect(&panel, &LayerPanelWidget::activeLayerTypeChanged,
                     [&type_signals](LayerType) { ++type_signals; });

    // Traço: só os pixels da camada do topo (L2) mudam.
    mark_rows();
    const QImage thumb_before = row_of(0)->thumb_label->pixmap().toImage();
    Tile* tile = l2->Grid().GetOrCreateTile(0, 0);
    std::fill_n(tile->Data(), Tile::PIXEL_COUNT, Color32(255, 0, 0, 255));
    tile->MarkDirty();
    l2->BumpRevision();
    panel.OnHistoryChanged();
    assert(rows_survived());
    assert(type_signals == 1);

    QElapsedTimer waited;
    waited.start();
    while (row_of(0)->thumb_label->pixmap().toImage() == thumb_before &&
           waited.elapsed() < kThumbnailTimeoutMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    assert(row_of(0)->thumb_label->pixmap().toImage() != thumb_before);
    assert(rows_survived());

    // Clique troca o realce sem reconstruir; o historyChanged seguinte não pode reconstruir à toa.
    panel.HandleLayerClick(0, Qt::NoModifier);
    panel.OnHistoryChanged();
    assert(rows_survived());

    // Nome novo aparece na linha: reconstrói.
    l2->SetName("Renomeada");
    panel.OnHistoryChanged();
    assert(!rows_survived());
    bool shows_new_name = false;
    for (const QLabel* label : row_of(0)->findChildren<QLabel*>()) {
        shows_new_name = shows_new_name || label->text() == "Renomeada";
    }
    assert(shows_new_name);

    // Camada ativa trocada por fora do painel: reconstrói.
    mark_rows();
    canvas->SetActiveLayerIndex(1);
    panel.OnHistoryChanged();
    assert(!rows_survived());

    // Camada nova: reconstrói com uma linha a mais.
    mark_rows();
    canvas->AddLayer("L3");
    panel.OnHistoryChanged();
    assert(list->count() == 3);
    assert(!rows_survived());
}

int main(int argc, char* argv[]) {
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QApplication app(argc, argv);

    TestSingleAndCtrlToggle();
    TestShiftRange();
    TestPruneAndCanvasIdentity();
    TestLayerPanelIntegration();
    TestHistoryChangeKeepsRows();

    std::cout << "[TestLayerSelection] Todos os testes (unitário + LayerPanelWidget) passaram!" << std::endl;
    return 0;
}
