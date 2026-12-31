// F38/F39 — grupos no canvas real: ocultar o grupo de cima esconde os netos na tela; mover e
// transformar (Ctrl+T) alcançam o conteúdo do grupo ativo e as camadas selecionadas no painel, com
// um passo de desfazer por gesto e os mesmos pixels da transformação feita camada a camada.
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/ui/canvas/canvas_key_handler.hpp"
#include "../src/ui/canvas/canvas_selection_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QStatusBar>
#include <QStringList>
#include <QTemporaryDir>
#include <cassert>
#include <cstring>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

constexpr int32_t kCanvasSize = 256;
constexpr int kWidgetSize = 420;
constexpr int kBlockSize = 40;
constexpr int kDragSteps = 8;
// Retângulo de seleção usado no Ctrl+T: cobre os blocos das três camadas do grupo.
const RectI kTransformRect(20, 20, 180, 160);

bool SameGrid(const SparseGrid& a, const SparseGrid& b) {
    if (a.ActiveTileCount() != b.ActiveTileCount()) {
        return false;
    }
    for (const auto& [key, tile] : a.Tiles()) {
        const Tile* other = b.GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        if (!other || std::memcmp(tile->Data(), other->Data(), Tile::BYTE_SIZE) != 0) {
            return false;
        }
    }
    return true;
}

void PaintBlock(Layer& layer, int x0, int y0, Color32 color) {
    for (int y = y0; y < y0 + kBlockSize; ++y) {
        for (int x = x0; x < x0 + kBlockSize; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
}

// Documento: camada de fora + grupo G { L1, L2, subgrupo S { L3 } }. Cada camada com um bloco.
struct Rig {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;
    Layer* outside = nullptr;
    Layer* group = nullptr;
    Layer* l1 = nullptr;
    Layer* l2 = nullptr;
    Layer* sub = nullptr;
    Layer* l3 = nullptr;

    Rig() {
        outside = canvas->GetLayer(0);
        group = canvas->AddFolder("G").get();
        l1 = canvas->AddLayer("L1").get();
        l2 = canvas->AddLayer("L2").get();
        sub = canvas->AddFolder("S").get();
        l3 = canvas->AddLayer("L3").get();
        l1->SetParentFolderId(group->Id());
        l2->SetParentFolderId(group->Id());
        sub->SetParentFolderId(group->Id());
        l3->SetParentFolderId(sub->Id());
        PaintBlock(*outside, 200, 200, Color32(10, 10, 10, 255));
        PaintBlock(*l1, 30, 30, Color32(220, 40, 40, 255));
        PaintBlock(*l2, 90, 50, Color32(40, 200, 60, 128));   // semitransparente
        PaintBlock(*l3, 60, 100, Color32(40, 60, 220, 255));

        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(kWidgetSize, kWidgetSize);
        widget->show();
        QApplication::processEvents();
    }

    void Activate(const Layer* layer) {
        canvas->SetActiveLayerIndex(static_cast<size_t>(canvas->FindLayerIndexById(layer->Id())));
    }

    std::vector<Layer*> GroupLayers() const { return {l1, l2, l3}; }

    QPointF Screen(double x, double y) const {
        const Vec2 s = widget->CanvasToScreen(Vec2(x, y), Vec2(widget->width() * 0.5, widget->height() * 0.5));
        return QPointF(s.x, s.y);
    }

    void Mouse(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        QMouseEvent ev(type, pos, widget->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget.get(), &ev);
    }

    void Drag(Vec2 from, Vec2 to) {
        Mouse(QEvent::MouseButtonPress, Screen(from.x, from.y), Qt::LeftButton);
        for (int i = 1; i <= kDragSteps; ++i) {
            const double t = static_cast<double>(i) / kDragSteps;
            Mouse(QEvent::MouseMove, Screen(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t), Qt::LeftButton);
        }
        Mouse(QEvent::MouseButtonRelease, Screen(to.x, to.y), Qt::NoButton);
    }

    void Key(int key) {
        QKeyEvent ev(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(widget.get(), &ev);
    }

    // As setas chegam ao canvas pelo registro de atalhos da janela; aqui o teste chama o mesmo
    // ponto de entrada (CanvasKeyHandler::Nudge) que ele chama.
    void Arrow(int dx, int dy) {
        CanvasKeyHandler::Nudge(*widget, dx, dy);
    }
};

std::vector<SparseGrid> Grids(const std::vector<Layer*>& layers) {
    std::vector<SparseGrid> grids;
    for (const Layer* layer : layers) {
        grids.push_back(layer->Grid());
    }
    return grids;
}

void TestHiddenTopGroupOnScreen() {
    std::cout << "[1] ocultar o grupo de cima esconde o neto na tela; mostrar devolve..." << std::endl;
    Rig r;
    const QPoint probe = r.Screen(80, 120).toPoint();          // dentro do bloco de L3 (neto de G)
    QApplication::processEvents();
    const QColor shown = r.widget->grab().toImage().pixelColor(probe);
    assert(shown.blue() > 150 && shown.red() < 100);

    r.group->SetVisible(false);
    r.widget->RecompositeAll();
    QApplication::processEvents();
    const QColor hidden = r.widget->grab().toImage().pixelColor(probe);
    assert(hidden == QColor(Qt::white));                        // sobrou o papel

    r.group->SetVisible(true);
    r.widget->RecompositeAll();
    QApplication::processEvents();
    assert(r.widget->grab().toImage().pixelColor(probe) == shown);
}

void TestMoveGroupByMouse() {
    std::cout << "[2] arrastar com o grupo ativo move tudo o que esta dentro, num passo so..." << std::endl;
    Rig r;
    const auto before = Grids(r.GroupLayers());
    const SparseGrid outside_before = r.outside->Grid();
    const size_t steps_before = r.widget->History().UndoSteps();

    r.Activate(r.group);
    r.widget->SetActiveTool(ToolId::Move);
    r.Drag(Vec2(100, 100), Vec2(130, 120));                     // +30, +20

    const auto layers = r.GroupLayers();
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(SameGrid(layers[i]->Grid(), before[i].Translated(30, 20)));
    }
    assert(SameGrid(r.outside->Grid(), outside_before));        // fora do grupo não anda
    assert(r.widget->History().UndoSteps() == steps_before + 1);

    r.widget->Undo();
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(SameGrid(layers[i]->Grid(), before[i]));
    }
    assert(r.widget->History().UndoSteps() == steps_before);
    r.widget->Redo();
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(SameGrid(layers[i]->Grid(), before[i].Translated(30, 20)));
    }
}

// A tela de agora tem de ser a mesma de recompor tudo do zero.
void AssertScreenIsFresh(Rig& r) {
    const QImage shown = r.widget->grab().toImage();
    r.widget->RecompositeAll();
    assert(shown == r.widget->grab().toImage());
}

// O arraste desloca as camadas na repintura e só recompõe o que está à vista; o resto espera.
void TestMoveDragKeepsScreenFresh() {
    std::cout << "[2b] a tela durante e depois do arraste = recompor do zero, tambem fora da vista..." << std::endl;
    Rig r;
    r.Activate(r.group);
    r.widget->SetActiveTool(ToolId::Move);
    r.widget->SetZoom(4.0f);   // parte dos ladrilhos fica fora da vista
    const SparseGrid start = r.l1->Grid();
    const QImage before = r.widget->grab().toImage();
    const auto drag_to = [&r](double x, double y) {
        r.Mouse(QEvent::MouseMove, r.Screen(x, y), Qt::LeftButton);
    };

    r.Mouse(QEvent::MouseButtonPress, r.Screen(100, 100), Qt::LeftButton);
    drag_to(160, 170);
    const QImage during = r.widget->grab().toImage();
    assert(during != before);
    assert(SameGrid(r.l1->Grid(), start.Translated(60, 70)));
    AssertScreenIsFresh(r);
    drag_to(100, 100);   // volta ao ponto de partida e solta antes de qualquer repintura
    r.Mouse(QEvent::MouseButtonRelease, r.Screen(100, 100), Qt::NoButton);
    assert(SameGrid(r.l1->Grid(), start));
    assert(r.widget->grab().toImage() == before);

    r.Drag(Vec2(100, 100), Vec2(140, 60));   // nenhuma repintura entre os movimentos
    assert(SameGrid(r.l1->Grid(), start.Translated(40, -40)));
    r.widget->grab();
    r.widget->SetZoom(1.0f);   // o que tinha ficado fora aparece agora
    AssertScreenIsFresh(r);
}

void TestNudgeSelectedLayers() {
    std::cout << "[3] setas movem as camadas selecionadas no painel; oculta viaja, bloqueada fica..." << std::endl;
    Rig r;
    // Seleção do painel: L1 (ativa), a de fora e L2, que está bloqueada.
    const std::vector<int> selected = {r.l1->Id(), r.outside->Id(), r.l2->Id()};
    CanvasSelectionHandler::SetLayerSelectionProvider(*r.widget, [selected]() { return selected; });
    r.outside->SetVisible(false);
    r.l2->SetLocked(true);
    const SparseGrid l1_before = r.l1->Grid();
    const SparseGrid outside_before = r.outside->Grid();
    const SparseGrid l2_before = r.l2->Grid();
    const SparseGrid l3_before = r.l3->Grid();
    const size_t steps_before = r.widget->History().UndoSteps();

    r.Activate(r.l1);
    r.widget->SetActiveTool(ToolId::Move);
    r.Arrow(1, 0);
    r.Arrow(1, 0);

    assert(SameGrid(r.l1->Grid(), l1_before.Translated(2, 0)));
    assert(SameGrid(r.outside->Grid(), outside_before.Translated(2, 0)));
    assert(SameGrid(r.l2->Grid(), l2_before));
    assert(SameGrid(r.l3->Grid(), l3_before));                  // não selecionada
    assert(r.widget->History().UndoSteps() == steps_before + 1);   // toques seguidos: um passo (F36a)

    r.widget->Undo();
    assert(SameGrid(r.l1->Grid(), l1_before));
    assert(SameGrid(r.outside->Grid(), outside_before));
}

// O gesto de transformação usado nos dois lados da comparação: puxa a alça do canto inferior direito
// (escala), desloca com as setas e confirma.
void TransformGesture(Rig& r) {
    r.widget->StartTransform();
    r.Drag(Vec2(kTransformRect.x1, kTransformRect.y1), Vec2(kTransformRect.x1 + 24, kTransformRect.y1 + 12));
    r.Arrow(-2, 0);
    r.Arrow(0, 1);
    r.Key(Qt::Key_Return);
    QApplication::processEvents();
}

void TestTransformGroupMatchesLayerByLayer() {
    std::cout << "[4] Ctrl+T no grupo = a mesma transformacao feita camada a camada..." << std::endl;
    // Referência: cada camada sozinha, com a mesma seleção (mesmo quadro, mesma matriz).
    Rig reference;
    for (Layer* layer : reference.GroupLayers()) {
        reference.canvas->GetSelection().SelectRect(kTransformRect);
        reference.Activate(layer);
        TransformGesture(reference);
    }

    Rig r;
    const auto before = Grids(r.GroupLayers());
    const SparseGrid outside_before = r.outside->Grid();
    const size_t steps_before = r.widget->History().UndoSteps();
    r.canvas->GetSelection().SelectRect(kTransformRect);
    const Selection selection_before = r.canvas->GetSelection().SharedSnapshot();
    r.Activate(r.group);
    TransformGesture(r);

    const auto layers = r.GroupLayers();
    const auto reference_layers = reference.GroupLayers();
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(!SameGrid(layers[i]->Grid(), before[i]));                         // mudou de fato
        assert(SameGrid(layers[i]->Grid(), reference_layers[i]->Grid()));        // igual à referência
    }
    assert(SameGrid(r.outside->Grid(), outside_before));
    assert(r.canvas->GetSelection().SameState(reference.canvas->GetSelection()));
    assert(r.widget->History().UndoSteps() == steps_before + 1);                 // um passo para as três

    r.widget->Undo();
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(SameGrid(layers[i]->Grid(), before[i]));
    }
    assert(r.canvas->GetSelection().SameState(selection_before));                // a seleção volta junto
    r.widget->Redo();
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(SameGrid(layers[i]->Grid(), reference_layers[i]->Grid()));
    }
}

void TestTransformGroupCancelRestores() {
    std::cout << "[5] Esc no meio do Ctrl+T do grupo devolve todas as camadas, sem passo no historico..." << std::endl;
    Rig r;
    const auto before = Grids(r.GroupLayers());
    const size_t steps_before = r.widget->History().UndoSteps();
    r.Activate(r.group);                                        // sem seleção: quadro = união do conteúdo
    r.widget->StartTransform();
    const auto layers = r.GroupLayers();
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(!SameGrid(layers[i]->Grid(), before[i]));        // o conteúdo foi levantado para o gizmo
    }
    r.Arrow(1, 0);
    r.Key(Qt::Key_Escape);
    for (size_t i = 0; i < layers.size(); ++i) {
        assert(SameGrid(layers[i]->Grid(), before[i]));
    }
    assert(r.widget->History().UndoSteps() == steps_before);

    // Depois de cancelar, o Ctrl+T numa camada só volta ao caminho de sempre.
    r.Activate(r.l1);
    r.widget->StartTransform();
    r.Arrow(1, 0);
    r.Key(Qt::Key_Return);
    assert(SameGrid(r.l1->Grid(), before[0].Translated(1, 0)));
    assert(SameGrid(r.l2->Grid(), before[1]));
    assert(r.widget->History().UndoSteps() == steps_before + 1);
}

void TestPanelSelectionReachesCanvas() {
    std::cout << "[6] janela real: as camadas marcadas no painel andam juntas..." << std::endl;
    StartMain window;
    window.show();
    QApplication::processEvents();
    const std::shared_ptr<Canvas> canvas = window.ActiveCanvas();
    Layer* first = canvas->GetLayer(0);
    Layer* second = canvas->AddLayer("Segunda").get();
    Layer* third = canvas->AddLayer("Terceira").get();
    PaintBlock(*first, 20, 20, Color32(200, 30, 30, 255));
    PaintBlock(*second, 80, 20, Color32(30, 200, 30, 255));
    PaintBlock(*third, 140, 20, Color32(30, 30, 200, 255));
    const SparseGrid first_before = first->Grid();
    const SparseGrid second_before = second->Grid();
    const SparseGrid third_before = third->Grid();

    // No painel: a primeira ativa e a segunda marcada junto (Ctrl+clique). A terceira fica de fora.
    canvas->SetActiveLayerIndex(0);
    LayerSelectionState& selection = window.GetLayerPanelWidget()->SelectionState();
    selection.SelectSingle(first->Id());
    selection.ToggleCtrl(second->Id(), first->Id());

    CanvasWidget& canvas_widget = *window.GetCanvasWidget();
    canvas_widget.SetActiveTool(ToolId::Move);
    const size_t steps_before = canvas_widget.History().UndoSteps();
    CanvasKeyHandler::Nudge(canvas_widget, 3, 0);

    assert(SameGrid(first->Grid(), first_before.Translated(3, 0)));
    assert(SameGrid(second->Grid(), second_before.Translated(3, 0)));
    assert(SameGrid(third->Grid(), third_before));
    assert(canvas_widget.History().UndoSteps() == steps_before + 1);
}

void TestMergeMenuActions() {
    std::cout << "[7] menu Camadas: Mesclar Visiveis e Achatar Imagem na janela real..." << std::endl;
    StartMain window;
    window.show();
    QApplication::processEvents();
    const std::shared_ptr<Canvas> canvas = window.ActiveCanvas();
    Layer* second = canvas->AddLayer("Segunda").get();
    Layer* hidden = canvas->AddLayer("Oculta").get();
    PaintBlock(*canvas->GetLayer(0), 20, 20, Color32(200, 30, 30, 255));
    PaintBlock(*second, 40, 40, Color32(30, 200, 30, 255));
    PaintBlock(*hidden, 60, 60, Color32(30, 30, 200, 255));
    hidden->SetVisible(false);
    const int hidden_id = hidden->Id();

    auto* merge_visible = window.findChild<QAction*>("actionMesclarVisiveis");
    auto* flatten = window.findChild<QAction*>("actionAchatarImagem");
    assert(merge_visible != nullptr && flatten != nullptr);
    CanvasWidget& canvas_widget = *window.GetCanvasWidget();
    const size_t steps_before = canvas_widget.History().UndoSteps();

    merge_visible->trigger();
    QApplication::processEvents();
    assert(canvas->LayerCount() == 2);                       // a mesclada e a oculta
    assert(canvas->FindLayerById(hidden_id) != nullptr);
    assert(canvas->ActiveLayer()->Grid().GetPixel(25, 25).a == 255 && canvas->ActiveLayer()->Grid().GetPixel(45, 45).g == 200);
    assert(canvas_widget.History().UndoSteps() == steps_before + 1);

    flatten->trigger();
    QApplication::processEvents();
    assert(canvas->LayerCount() == 1);                       // a oculta saiu
    assert(canvas_widget.History().UndoSteps() == steps_before + 2);

    canvas_widget.Undo();
    canvas_widget.Undo();
    assert(canvas->LayerCount() == 3 && canvas->FindLayerById(hidden_id) != nullptr);
}

// Mesclar que não pode ser feito diz por quê, e o documento fica como estava.
void TestRefusedMergeSaysWhy() {
    std::cout << "[8] mesclagem recusada avisa o motivo (pasta, Linework, trava, sem camada abaixo)..." << std::endl;
    StartMain window;
    window.show();
    QApplication::processEvents();
    const std::shared_ptr<Canvas> canvas = window.ActiveCanvas();
    LayerPanelWidget& panel = *window.GetLayerPanelWidget();
    CanvasBusyOverlay& overlay = *window.GetCanvasWidget()->BusyOverlay();
    QStringList reasons;
    QObject::connect(&panel, &LayerPanelWidget::actionRefused, &panel, [&](const QString& reason) { reasons << reason; });

    const auto refuse_at = [&](size_t index) {
        canvas->SetActiveLayerIndex(index);
        const int before = reasons.size();
        const size_t layers = canvas->LayerCount();
        const size_t steps = window.GetCanvasWidget()->History().UndoSteps();
        panel.OnMergeDownClicked();
        assert(reasons.size() == before + 1 && canvas->LayerCount() == layers);
        assert(window.GetCanvasWidget()->History().UndoSteps() == steps);
        assert(overlay.IsBusy() && overlay.Text() == reasons.back() && overlay.Tone() == BusyTone::Warning);
        assert(window.statusBar()->currentMessage() == reasons.back());
    };
    refuse_at(0);                                                   // sem camada abaixo
    panel.OnMergeVisibleClicked();                                  // uma camada só
    panel.OnFlattenClicked();
    assert(reasons.size() == 3 && canvas->LayerCount() == 1);

    const auto add = [&](LayerType type) {
        auto layer = std::make_shared<Layer>("Camada", type);
        layer->SetId(canvas->NextLayerId());
        canvas->InsertLayer(canvas->LayerCount(), layer);
    };
    add(LayerType::Folder);
    refuse_at(1);                                                   // a própria pasta
    add(LayerType::Raster);
    refuse_at(2);                                                   // pasta embaixo
    add(LayerType::VectorLinework);
    add(LayerType::Raster);
    refuse_at(4);                                                   // Linework embaixo
    reasons.removeDuplicates();
    assert(reasons.size() == 6);                                    // cada caso com o seu texto

    add(LayerType::Raster);
    Layer& upper = *canvas->GetLayer(5);
    Layer& lower = *canvas->GetLayer(4);
    Layer& folder = *canvas->GetLayer(1);
    lower.SetLocked(true);
    refuse_at(5);                                                   // a de baixo travada
    lower.SetLocked(false);
    upper.SetLocked(true);
    refuse_at(5);                                                   // a de cima travada
    upper.SetLocked(false);
    lower.SetParentFolderId(folder.Id());
    folder.SetLocked(true);
    refuse_at(5);                                                   // só a pasta em volta travada
    folder.SetLocked(false);
    lower.SetParentFolderId(0);
    reasons.removeDuplicates();
    assert(reasons.size() == 7);
    canvas->SetActiveLayerIndex(5);
    panel.OnMergeDownClicked();
    assert(reasons.size() == 7 && canvas->LayerCount() == 5);       // a que pode, mescla sem aviso
}

} // namespace

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    TestHiddenTopGroupOnScreen();
    TestMoveGroupByMouse();
    TestMoveDragKeepsScreenFresh();
    TestNudgeSelectedLayers();
    TestTransformGroupMatchesLayerByLayer();
    TestTransformGroupCancelRestores();
    TestPanelSelectionReachesCanvas();
    TestMergeMenuActions();
    TestRefusedMergeSaysWhy();
    std::cout << "GroupGesturesUi: todos os testes passaram." << std::endl;
    return 0;
}
