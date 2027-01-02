// F14/C2 — ganchos de edicao do Draw Coop na interface (widgets reais, eventos de mouse reais).
// CanvasWidget: traco observado/vetado, edicoes nao sincronizadas travadas.
// LayerPanelWidget: "Nova camada" vira pedido, operacoes estruturais travadas, faixa do dono.

#include "net/coop_plane.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/canvas/canvas_selection_handler.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"

#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <algorithm>
#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

void Mouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

void DrawStroke(CanvasWidget& widget) {
    const QPointF start(200.0, 200.0);
    Mouse(widget, QEvent::MouseButtonPress, start, Qt::LeftButton);
    for (int i = 1; i <= 6; ++i) {
        Mouse(widget, QEvent::MouseMove, start + QPointF(8.0 * i, 4.0 * i), Qt::LeftButton);
    }
    Mouse(widget, QEvent::MouseButtonRelease, start + QPointF(48.0, 24.0), Qt::NoButton);
    QApplication::processEvents();
}

size_t PaintedTiles(const Canvas& canvas) {
    return canvas.ActiveLayer()->Grid().ActiveTileCount();
}

struct StrokeLog {
    int begins = 0;
    int points = 0;
    int ends = 0;
    int begin_layer = -1;
    int end_layer = -1;
    size_t end_old_tiles = 0;
    StabilizerLevel stabilizer = StabilizerLevel::Off;
    int blocked = 0;
    int undos = 0;
    int redos = 0;
    int deltas = 0;
    int joined_deltas = 0;            // F39d: deltas marcados como "mesmo gesto do anterior"
    std::vector<int> delta_layers;
    QString last_blocked;
};

CanvasWidget::CoopEditHooks RecordingHooks(StrokeLog& log, bool allow, bool block_edits) {
    CanvasWidget::CoopEditHooks hooks;
    hooks.allow_stroke = [allow](int) { return allow; };
    hooks.in_session = [block_edits]() { return block_edits; };
    hooks.submit_delta = [&log](int layer, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                                const std::unordered_map<uint64_t, TilePtr>&, bool join_previous) {
        if (!tiles.empty()) {
            ++log.deltas;
            log.delta_layers.push_back(layer);
            log.joined_deltas += join_previous ? 1 : 0;
        }
    };
    hooks.request_undo = [&log]() { ++log.undos; };
    hooks.request_redo = [&log]() { ++log.redos; };
    hooks.stroke_begin = [&log](int layer, const BrushParams& params, Color32, const StrokePoint&) {
        ++log.begins;
        log.begin_layer = layer;
        log.stabilizer = params.stabilizer;
    };
    hooks.stroke_point = [&log](const StrokePoint&) { ++log.points; };
    hooks.stroke_end = [&log](int layer, const std::unordered_map<uint64_t, TilePtr>& old_tiles) {
        ++log.ends;
        log.end_layer = layer;
        log.end_old_tiles = old_tiles.size();
    };
    hooks.blocks_edit = [&log, block_edits](const QString& what) {
        if (block_edits) {
            ++log.blocked;
            log.last_blocked = what;
        }
        return block_edits;
    };
    return hooks;
}

} // namespace

static void TestStrokeIsObserved() {
    std::cout << "[Teste 1] Traco com mouse: comeco, pontos e fim chegam ao gancho..." << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);
    engine.SetStabilizerLevel(static_cast<int>(StabilizerLevel::L3));

    StrokeLog log;
    widget.SetCoopEditHooks(RecordingHooks(log, true, false));
    DrawStroke(widget);
    std::cout << "  begin=" << log.begins << " pontos=" << log.points << " end=" << log.ends
              << " tiles_antigos=" << log.end_old_tiles << std::endl;
    assert(log.begins == 1 && log.ends == 1 && log.points >= 1);
    assert(log.begin_layer == canvas->ActiveLayer()->Id() && log.end_layer == log.begin_layer);
    assert(log.end_old_tiles > 0 && PaintedTiles(*canvas) > 0);
    // O nivel EFETIVO do estabilizador vai junto (o Host reproduz o mesmo traco).
    assert(log.stabilizer == StabilizerLevel::L3);
}

static void TestStrokeVetoPaintsNothing() {
    std::cout << "[Teste 2] Camada sem permissao: o traco nem comeca e nada e pintado..." << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);

    StrokeLog log;
    widget.SetCoopEditHooks(RecordingHooks(log, false, false));
    DrawStroke(widget);
    assert(log.begins == 0 && log.ends == 0);
    assert(PaintedTiles(*canvas) == 0);
    assert(!widget.History().CanUndo());
}

static void TestUnsyncedEditsAreBlocked() {
    std::cout << "[Teste 3] C4: desfazer, refazer, balde e transformar sincronizam; recorte segue travado..."
              << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);
    DrawStroke(widget);   // sem ganchos: vai para o historico
    assert(widget.History().CanUndo());

    StrokeLog log;
    widget.SetCoopEditHooks(RecordingHooks(log, true, true));
    widget.Undo();
    assert(widget.History().CanUndo() && log.undos == 1);
    widget.Redo();
    assert(log.redos == 1 && log.undos == 1 && widget.History().CanUndo());

    widget.SetActiveTool(ToolId::Bucket);
    Mouse(widget, QEvent::MouseButtonPress, QPointF(160, 160), Qt::LeftButton);
    Mouse(widget, QEvent::MouseButtonRelease, QPointF(160, 160), Qt::NoButton);
    QApplication::processEvents();
    assert(log.deltas == 1);

    widget.StartTransform();
    widget.Undo();   // cancela a transformacao ativa em vez de chamar request_undo
    assert(log.undos == 1);

    widget.ExecuteCrop();
    assert(log.last_blocked == "Recortar o canvas");

    // Fora de sala (ganchos vazios) tudo volta ao normal.
    widget.SetCoopEditHooks({});
    widget.Undo();   // desfaz Balde
    widget.Undo();   // desfaz Traco
    assert(!widget.History().CanUndo());
}

static void TestLayerPanelHooks() {
    std::cout << "[Teste 4] Painel: Nova camada/Linework, mesclar e duplicar viram pedido; faixa do dono..."
              << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    LayerPanelWidget panel(canvas);
    panel.resize(300, 400);
    panel.show();
    QApplication::processEvents();
    canvas->AddLayer("De cima");   // com uma embaixo, para ter o que mesclar
    panel.RefreshList();
    const size_t layers_before = canvas->LayerCount();
    const int base_id = canvas->ActiveLayer()->Id();

    int add_requests = 0;
    int above = -2;
    QString blocked;
    LayerPanelWidget::CoopLayerHooks hooks;
    hooks.in_session = []() { return true; };
    hooks.add_layer = [&](const std::string&, int above_layer_id) {
        ++add_requests;
        above = above_layer_id;
    };
    hooks.notify_blocked = [&](const QString& what) { blocked = what; };
    int merged = -1;
    std::vector<int> duplicated;
    hooks.merge_down = [&](int layer_id) { merged = layer_id; };
    hooks.duplicate = [&](int layer_id) { duplicated.push_back(layer_id); };
    int linework_requests = 0;
    int linework_above = -2;
    hooks.add_linework_layer = [&](const std::string&, int above_layer_id) {
        ++linework_requests;
        linework_above = above_layer_id;
    };
    hooks.owner_of = [](int, QColor& color, QString& nick) {
        color = QColor(0x1E, 0x88, 0xE5);
        nick = "Ana";
        return true;
    };
    panel.SetCoopHooks(hooks);

    panel.OnNewLayerClicked();
    assert(add_requests == 1 && above == base_id);
    assert(canvas->LayerCount() == layers_before);   // quem cria e o Host, nao o painel

    // C3a: mesclar e duplicar mexem em pixels — pedido ao Host, nada muda aqui ate a resposta.
    // O que não pode ser mesclado nem vira pedido: o painel já diz o motivo.
    canvas->ActiveLayer()->SetLocked(true);
    panel.OnMergeDownClicked();
    assert(merged == -1);
    canvas->ActiveLayer()->SetLocked(false);
    panel.OnMergeDownClicked();
    assert(merged == base_id && canvas->LayerCount() == layers_before);
    assert(panel.CoopRequestsDuplicate(canvas->ActiveLayer()));
    assert(duplicated == std::vector<int>{base_id} && canvas->LayerCount() == layers_before);
    // C3b: "Nova camada Linework" tambem vira pedido ao Host (ele aloca id e o tipo da camada).
    panel.OnNewLineworkLayerClicked();
    assert(linework_requests == 1 && linework_above == base_id && canvas->LayerCount() == layers_before);

    bool has_owner_stripe = false;
    for (QLabel* label : panel.findChildren<QLabel*>()) {
        if (label->toolTip() == "Camada de Ana") {
            has_owner_stripe = true;
        }
    }
    assert(has_owner_stripe);

    // Fora de sala: o painel cria camadas localmente como sempre, sem faixa.
    panel.SetCoopHooks({});
    panel.OnNewLayerClicked();
    assert(canvas->LayerCount() == layers_before + 1);
    // As linhas antigas da lista saem com deleteLater(): processa antes de inspecionar.
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    for (QLabel* label : panel.findChildren<QLabel*>()) {
        assert(label->toolTip() != "Camada de Ana");
    }
}

static uint64_t HashLayer(const Layer& layer, int32_t w, int32_t h) {
    uint64_t hash = 1469598103934665603ULL;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const Color32 c = layer.Grid().GetPixel(x, y);
            hash = (hash ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) *
                   1099511628211ULL;
        }
    }
    return hash;
}

static void TestCatchUpSyncsWithRemoteEngine() {
    std::cout << "[Teste 5] Catch-up do estabilizador vai para o gancho: previa == Host..." << std::endl;
    auto local_canvas = std::make_shared<Canvas>(256, 256, 300.0);
    auto remote_canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine local_engine;
    BrushEngine remote_engine;
    Renderer renderer(1);
    CanvasWidget widget(local_canvas, local_engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);
    local_engine.SetStabilizerLevel(static_cast<int>(StabilizerLevel::S5));

    CanvasWidget::CoopEditHooks hooks;
    hooks.allow_stroke = [](int) { return true; };
    hooks.stroke_begin = [&](int layer_id, const BrushParams& params, Color32 color,
                             const StrokePoint& first) {
        remote_engine.SetParams(params);
        remote_engine.SetActiveColor(color);
        remote_engine.SetStabilizerLevel(static_cast<int>(params.stabilizer));
        remote_engine.SetTargetLayerId(layer_id);
        remote_engine.BeginStroke(*remote_canvas, first);
    };
    hooks.stroke_point = [&](const StrokePoint& pt) {
        remote_engine.UpdateStroke(*remote_canvas, pt);
    };
    hooks.stroke_end = [&](int, const std::unordered_map<uint64_t, TilePtr>&) {
        remote_engine.EndStroke(*remote_canvas);
    };
    widget.SetCoopEditHooks(std::move(hooks));

    const QPointF start(80.0, 80.0);
    Mouse(widget, QEvent::MouseButtonPress, start, Qt::LeftButton);
    Mouse(widget, QEvent::MouseMove, start + QPointF(60.0, 30.0), Qt::LeftButton);
    Mouse(widget, QEvent::MouseMove, start + QPointF(120.0, 90.0), Qt::LeftButton);
    // Pausa suficiente para o catch_up_timer_ (16 ms) disparar varias vezes com o estabilizador S-5.
    QElapsedTimer wait;
    wait.start();
    while (wait.elapsed() < 120) {
        QApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    Mouse(widget, QEvent::MouseButtonRelease, start + QPointF(120.0, 90.0), Qt::NoButton);
    QApplication::processEvents();

    const uint64_t local_hash = HashLayer(*local_canvas->ActiveLayer(), 256, 256);
    const uint64_t remote_hash = HashLayer(*remote_canvas->ActiveLayer(), 256, 256);
    assert(local_hash == remote_hash);
}

// F39d/F14: mover uma pasta na sala (com subpasta e máscaras) é um comando só; o que a sala não aceita por
// comando vai por delta, no mesmo gesto; com uma camada que não posso editar, nada acontece.
static void TestGroupMoveInRoom() {
    std::cout << "[Teste 6] Mover em grupo na sala: um comando para a pasta inteira..." << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    canvas->AddLayer("B", LayerType::Raster);
    const int a = canvas->GetLayer(0)->Id();
    const int b = canvas->GetLayer(1)->Id();
    canvas->FindLayerById(a)->Grid().SetPixel(40, 40, Color32(200, 0, 0, 255));
    canvas->FindLayerById(b)->Grid().SetPixel(80, 80, Color32(0, 0, 200, 255));
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    canvas->AddLayer("Subpasta", LayerType::Folder);
    canvas->AddLayer("Pasta", LayerType::Folder);
    const int inner = canvas->GetLayer(2)->Id();
    const int folder = canvas->GetLayer(3)->Id();
    canvas->FindLayerById(a)->SetParentFolderId(inner);
    canvas->FindLayerById(inner)->SetParentFolderId(folder);
    canvas->FindLayerById(b)->SetParentFolderId(folder);
    for (const int id : {b, folder}) {
        canvas->FindLayerById(id)->EnableMask();
        canvas->FindLayerById(id)->MaskGrid().SetPixel(90, 90, Color32(0, 0, 0, 255));
    }
    canvas->SetActiveLayerIndex(3);   // só a pasta escolhida: o que está dentro vai junto

    StrokeLog log;
    CanvasWidget::CoopEditHooks hooks = RecordingHooks(log, true, false);
    hooks.in_session = []() { return true; };
    int commands = 0;
    std::vector<int> planes;
    hooks.submit_move = [&](const Coop::MoveBase& base, Coop::PlaneMove move) {
        ++commands;
        assert(move.dx == 5 && move.dy == 0);
        for (const auto& [plane, before] : base.planes) {
            planes.push_back(plane);
        }
        return Coop::MoveSent{true, {b}};   // a sala não aceitou a camada B por comando
    };
    widget.SetCoopEditHooks(hooks);
    widget.MoveActiveLayer(5, 0);
    QApplication::processEvents();
    std::cout << "  comandos=" << commands << " planos=" << planes.size() << " deltas=" << log.deltas << std::endl;
    std::sort(planes.begin(), planes.end());
    std::vector<int> expected{a, b, Coop::MaskPlaneOf(b), Coop::MaskPlaneOf(folder)};
    std::sort(expected.begin(), expected.end());
    assert(commands == 1 && planes == expected);
    assert(log.deltas == 1 && log.joined_deltas == 1 && log.delta_layers.front() == b);
    assert(canvas->FindLayerById(a)->Grid().GetPixel(45, 40).a == 255);
    assert(canvas->FindLayerById(b)->Grid().GetPixel(85, 80).a == 255);

    // Uma das camadas é de outro participante: nada se move.
    StrokeLog veto;
    CanvasWidget::CoopEditHooks deny = RecordingHooks(veto, true, false);
    deny.in_session = []() { return true; };
    deny.allow_stroke = [b](int id) { return id != b; };
    widget.SetCoopEditHooks(deny);
    widget.MoveActiveLayer(5, 0);
    QApplication::processEvents();
    assert(veto.deltas == 0);
    assert(canvas->FindLayerById(a)->Grid().GetPixel(45, 40).a == 255);
}

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);
    TestStrokeIsObserved();
    TestStrokeVetoPaintsNothing();
    TestUnsyncedEditsAreBlocked();
    TestLayerPanelHooks();
    TestCatchUpSyncsWithRemoteEngine();
    TestGroupMoveInRoom();
    std::cout << "CoopEditUi: todos os testes passaram." << std::endl;
    return 0;
}
