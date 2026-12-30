#include "../src/brush/brush_engine.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/core/linework/linework_spline.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/canvas/canvas_selection_handler.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QStyleHints>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int32_t kCanvasSize = 256;
constexpr int kWidgetSize = 400;

struct Rig {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;
    Layer* linework = nullptr;

    Rig() {
        linework = canvas->AddLayer("Linhas", LayerType::VectorLinework).get();
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(kWidgetSize, kWidgetSize);
        widget->show();
        QApplication::processEvents();
    }

    const LineworkModel& Model() const { return *linework->Linework(); }

    QPointF Screen(double x, double y) const {
        const Vec2 s = widget->CanvasToScreen(Vec2(x, y), Vec2(widget->width() * 0.5, widget->height() * 0.5));
        return QPointF(s.x, s.y);
    }

    void Mouse(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons,
               Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QMouseEvent ev(type, pos, widget->mapToGlobal(pos), Qt::LeftButton, buttons, mods);
        QApplication::sendEvent(widget.get(), &ev);
    }

    void Click(double x, double y, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        Mouse(QEvent::MouseButtonPress, Screen(x, y), Qt::LeftButton, mods);
        Mouse(QEvent::MouseButtonRelease, Screen(x, y), Qt::NoButton, mods);
    }

    void Drag(Vec2 from, Vec2 to, int steps = 12, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        Mouse(QEvent::MouseButtonPress, Screen(from.x, from.y), Qt::LeftButton, mods);
        for (int i = 1; i <= steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            Mouse(QEvent::MouseMove, Screen(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t), Qt::LeftButton);
        }
        Mouse(QEvent::MouseButtonRelease, Screen(to.x, to.y), Qt::NoButton);
    }

    void Pen(QEvent::Type type, QPointF pos, double pressure) {
        QTabletEvent ev(type, QPointingDevice::primaryPointingDevice(), pos, widget->mapToGlobal(pos), pressure, 0, 0,
                        0, 0, 0, Qt::NoModifier, Qt::LeftButton, pressure > 0 ? Qt::LeftButton : Qt::NoButton);
        ev.setTimestamp(pen_time_ms);
        QApplication::sendEvent(widget.get(), &ev);
    }

    // Um toque da caneta `wait_ms` depois do anterior, a `offset` pixels de tela do ponto.
    void Tap(double x, double y, quint64 wait_ms, QPointF offset = {}) {
        pen_time_ms += wait_ms;
        const QPointF pos = Screen(x, y) + offset;
        Pen(QEvent::TabletPress, pos, 0.5);
        Pen(QEvent::TabletMove, pos + QPointF(2, 1), 0.5);   // a mão treme
        Pen(QEvent::TabletRelease, pos + QPointF(2, 1), 0);
    }

    quint64 pen_time_ms = 1000;

    void Key(int key) {
        QKeyEvent ev(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(widget.get(), &ev);
    }
};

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

// Pixels da camada = o que o modelo dela dá.
bool PixelsMatchModel(const Rig& r) {
    SparseGrid expected;
    RasterizeAllLinework(r.Model(), expected);
    return SameGrid(r.linework->Grid(), expected);
}

} // namespace

static void TestPenCreatesStrokeAndUndo() {
    std::cout << "[Teste 1] Pen desenha traço vetorial; desfazer remove..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkPen);
    r.Drag(Vec2(40, 120), Vec2(200, 150));
    assert(r.Model().Strokes().size() == 1);
    assert(r.Model().Strokes()[0].nodes.size() >= 2);
    assert(r.linework->Grid().ActiveTileCount() > 0);
    // Mouse não tem pressão: todos os nós com pressão cheia e o meio do traço opaco
    for (const ControlNode& n : r.Model().Strokes()[0].nodes) {
        assert(n.pressure == kLineworkDefaultPressure);
    }
    assert(r.linework->Grid().GetPixel(120, 135).a == 255);
    // O que o usuário VÊ: o traço aparece na tela sem precisar de recomposição total
    QApplication::processEvents();
    const QPointF on_screen = r.Screen(120, 135);
    const QColor seen = r.widget->grab().toImage().pixelColor(on_screen.toPoint());
    assert(seen.lightness() < 128);
    r.widget->Undo();
    assert(r.Model().Empty());
    assert(r.linework->Grid().ActiveTileCount() == 0);
    r.widget->Redo();
    assert(r.Model().Strokes().size() == 1);
}

static void TestRasterToolsDoNotWrite() {
    std::cout << "[Teste 2] Pincel e balde raster não escrevem na camada Linework..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkPen);
    r.Drag(Vec2(40, 60), Vec2(200, 60));
    const SparseGrid before = r.linework->Grid();
    r.widget->SetActiveTool(ToolId::Pen);
    r.Drag(Vec2(40, 180), Vec2(200, 200));
    r.widget->SetActiveTool(ToolId::Bucket);
    r.Click(128, 220);
    assert(SameGrid(r.linework->Grid(), before));
    assert(r.Model().Strokes().size() == 1);
}

static void TestCurveAndLine() {
    std::cout << "[Teste 3] Curve (Enter) e Line (duplo clique) criam traços por nós..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkCurve);
    r.Click(40, 40);
    r.Click(120, 100);
    r.Click(200, 40);
    r.Key(Qt::Key_Return);
    assert(r.Model().Strokes().size() == 1);
    assert(r.Model().Strokes()[0].nodes.size() == 3);
    assert(r.Model().Strokes()[0].interpolation == LineworkInterpolation::Smooth);

    r.widget->SetActiveTool(ToolId::LineworkLine);
    r.Click(40, 200);
    r.Click(120, 160);
    r.Click(200, 200);
    r.Mouse(QEvent::MouseButtonDblClick, r.Screen(200, 200), Qt::LeftButton);
    r.Mouse(QEvent::MouseButtonRelease, r.Screen(200, 200), Qt::NoButton);
    assert(r.Model().Strokes().size() == 2);
    assert(r.Model().Strokes()[1].nodes.size() == 3);
    assert(r.Model().Strokes()[1].interpolation == LineworkInterpolation::Linear);

    // Esc descarta a curva em andamento
    r.widget->SetActiveTool(ToolId::LineworkCurve);
    r.Click(60, 120);
    r.Click(90, 130);
    r.Key(Qt::Key_Escape);
    r.Key(Qt::Key_Return);
    assert(r.Model().Strokes().size() == 2);
}

// Curva/linha em andamento ainda não está no documento: o desfazer tira o último nó clicado, sem
// tocar no que já foi desenhado. Sem nós pendentes, volta a ser o desfazer do documento.
static void TestUndoDuringCurveRemovesLastNode() {
    std::cout << "[Teste 3b] Desfazer no meio da curva tira o ultimo no, nao um traco antigo..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkPen);
    r.Drag(Vec2(40, 220), Vec2(200, 230));
    assert(r.Model().Strokes().size() == 1);

    r.widget->SetActiveTool(ToolId::LineworkCurve);
    r.Click(40, 40);
    r.Click(120, 100);
    r.Click(200, 40);
    r.widget->Undo();                               // tira o terceiro nó
    assert(r.Model().Strokes().size() == 1);        // o traço da caneta continua lá
    r.Key(Qt::Key_Return);
    assert(r.Model().Strokes().size() == 2);
    assert(r.Model().Strokes()[1].nodes.size() == 2);

    r.widget->Undo();                               // sem curva em andamento: desfaz a curva
    assert(r.Model().Strokes().size() == 1);

    r.Click(60, 60);
    r.widget->Undo();                               // tira o único nó: a curva em andamento acaba
    r.Key(Qt::Key_Return);
    assert(r.Model().Strokes().size() == 1);
    r.widget->Undo();                               // agora sim, o traço da caneta
    assert(r.Model().Empty());
}

static void TestPenDoubleTap() {
    std::cout << "[Teste 3c] Dois toques da caneta terminam a curva; toques separados põem nós..." << std::endl;
    const quint64 quick = static_cast<quint64>(QGuiApplication::styleHints()->mouseDoubleClickInterval()) / 2;
    const quint64 slow = quick * 4;
    for (const ToolId tool : {ToolId::LineworkCurve, ToolId::LineworkLine}) {
        Rig r;
        r.widget->SetActiveTool(tool);
        r.Tap(40, 40, slow);
        r.Tap(120, 100, quick);   // depressa, mas longe: é outro nó
        r.Tap(200, 40, slow);
        assert(r.Model().Empty());
        r.Tap(200, 40, quick, QPointF(6, -5));
        assert(r.Model().Strokes().size() == 1 && r.Model().Strokes()[0].nodes.size() == 3);
        for (const ControlNode& node : r.Model().Strokes()[0].nodes) {
            assert(!node.tangent_in && !node.tangent_out);   // tremer não curva
        }
        r.Tap(200, 40, quick);   // um terceiro toque não começa outro traço
        r.Key(Qt::Key_Return);
        r.Tap(200, 40, slow);
        r.Tap(208, 40, slow);   // perto, mas devagar: dois nós
        r.Key(Qt::Key_Return);
        assert(r.Model().Strokes().size() == 2 && r.Model().Strokes()[1].nodes.size() == 2);
    }
}

static void TestPullAndClose() {
    std::cout << "[Teste 3d] Arrastar ao pôr o nó curva a linha; tocar no primeiro nó fecha..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkCurve);
    r.Click(40, 128);
    r.Drag(Vec2(128, 60), Vec2(168, 60));
    if (const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS"); !folder.isEmpty()) {
        r.Mouse(QEvent::MouseButtonPress, r.Screen(200, 128), Qt::LeftButton);
        r.Mouse(QEvent::MouseMove, r.Screen(200, 170), Qt::LeftButton);
        r.widget->grab().save(folder + "/linework_puxando.png");
        r.Mouse(QEvent::MouseButtonRelease, r.Screen(200, 170), Qt::NoButton);
        r.widget->Undo();
    }
    r.Click(200, 128);
    r.Click(41, 129);
    assert(r.Model().Strokes().size() == 1);
    const LineworkStroke& shape = r.Model().Strokes()[0];
    assert(shape.is_closed && shape.nodes.size() == 3 && PixelsMatchModel(r));
    assert(!shape.nodes[0].tangent_out && shape.nodes[1].tangent_out);
    assert(std::abs(shape.nodes[1].tangent_out->x - 120) < 3 && std::abs(shape.nodes[1].tangent_out->y) < 3);
    r.Mouse(QEvent::MouseButtonDblClick, r.Screen(41, 129), Qt::LeftButton);
    r.Mouse(QEvent::MouseButtonRelease, r.Screen(41, 129), Qt::NoButton);
    r.Key(Qt::Key_Return);
    assert(r.Model().Strokes().size() == 1);
    r.widget->Undo();
    assert(r.Model().Empty());
}

static void TestCurveHandles() {
    std::cout << "[Teste 4b] Edit: alças de curva, alça solta com Ctrl, quina e curva..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkCurve);
    r.Click(40, 128);
    r.Click(128, 128);
    r.Click(216, 128);
    r.Key(Qt::Key_Return);
    const LineworkStrokeId id = r.Model().Strokes()[0].id;
    const auto node = [&] { return r.Model().FindStroke(id)->nodes[1]; };
    const auto handles = [&] { return HandlesOf(*r.Model().FindStroke(id), 1); };
    const SparseGrid straight = r.linework->Grid();

    r.widget->SetActiveTool(ToolId::LineworkEdit);
    r.Click(128, 128);   // escolhe
    assert(SameGrid(r.linework->Grid(), straight));
    r.Drag(*handles().out, Vec2(128, 60));   // a outra gira junto, com o comprimento dela
    assert(std::abs(handles().out->x - 128) < 1.5 && std::abs(handles().out->y - 60) < 1.5);
    assert(std::abs(handles().in->x - 128) < 1.5 && handles().in->y > 150);
    assert(PixelsMatchModel(r));
    r.widget->Undo();
    assert(SameGrid(r.linework->Grid(), straight));

    const Vec2 kept = *handles().in;
    r.Drag(*handles().out, Vec2(128, 60), 12, Qt::ControlModifier);   // só uma
    assert((*handles().in - kept).Length() < 1e-9 && !IsSmoothNode(*r.Model().FindStroke(id), 1));
    if (const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS"); !folder.isEmpty()) {
        r.widget->grab().save(folder + "/linework_alcas.png");
    }
    r.widget->Undo();

    r.Drag(Vec2(128, 128), Vec2(128, 60));
    const quint64 quick = static_cast<quint64>(QGuiApplication::styleHints()->mouseDoubleClickInterval()) / 2;
    r.Tap(128, 60, quick * 4);
    const Vec2 settled = node().position;   // tocar tremendo não move o nó
    r.Tap(128, 60, quick);
    assert(!IsSmoothNode(*r.Model().FindStroke(id), 1) && PixelsMatchModel(r));
    assert((node().position - settled).Length() < 1e-9 && r.Model().FindStroke(id)->nodes.size() == 3);
    r.Mouse(QEvent::MouseMove, r.Screen(128, 60), Qt::NoButton);
    r.Mouse(QEvent::MouseButtonDblClick, r.Screen(128, 60), Qt::LeftButton);
    r.Mouse(QEvent::MouseButtonRelease, r.Screen(128, 60), Qt::NoButton);
    assert(!node().tangent_in && !node().tangent_out);
}

static void TestEditAndPressure() {
    std::cout << "[Teste 4] Edit arrasta/apaga nó; Pressure muda a pressão; cada um = 1 undo..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkLine);
    r.Click(40, 128);
    r.Click(128, 128);
    r.Click(216, 128);
    r.Key(Qt::Key_Return);
    const LineworkStrokeId sid = r.Model().Strokes()[0].id;

    r.widget->SetActiveTool(ToolId::LineworkEdit);
    r.Drag(Vec2(128, 128), Vec2(128, 60));
    const ControlNode moved = r.Model().FindStroke(sid)->nodes[1];
    assert(std::abs(moved.position.y - 60) < 1.5);
    r.widget->Undo();
    assert(std::abs(r.Model().FindStroke(sid)->nodes[1].position.y - 128) < 1e-9);

    r.widget->SetActiveTool(ToolId::LineworkPressure);
    const QPointF start = r.Screen(40, 128);
    r.Mouse(QEvent::MouseButtonPress, start, Qt::LeftButton);
    r.Mouse(QEvent::MouseMove, start + QPointF(50, 0), Qt::LeftButton);
    r.Mouse(QEvent::MouseButtonRelease, start + QPointF(50, 0), Qt::NoButton);
    const float pressure = r.Model().FindStroke(sid)->nodes[0].pressure;
    assert(std::abs(pressure - 1.5f) < 0.01f);

    r.widget->SetActiveTool(ToolId::LineworkEdit);
    r.Click(216, 128, Qt::ControlModifier);
    assert(r.Model().FindStroke(sid)->nodes.size() == 2);
}

static void TestWeightColorEraser() {
    std::cout << "[Teste 5] Weight, Color e Eraser agem no traço clicado..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkLine);
    r.Click(40, 80);
    r.Click(216, 80);
    r.Key(Qt::Key_Return);
    r.Click(40, 180);
    r.Click(216, 180);
    r.Key(Qt::Key_Return);
    const LineworkStrokeId upper = r.Model().Strokes()[0].id;
    const LineworkStrokeId lower = r.Model().Strokes()[1].id;

    r.widget->SetLineworkWeight(12);
    r.widget->SetActiveTool(ToolId::LineworkWeight);
    r.Click(128, 80);
    for (const ControlNode& n : r.Model().FindStroke(upper)->nodes) {
        assert(n.weight == 12);
    }

    const Color32 red(220, 30, 30);
    r.engine.SetActiveColor(red);
    r.widget->SetActiveTool(ToolId::LineworkColor);
    r.Click(128, 180);
    for (const ControlNode& n : r.Model().FindStroke(lower)->nodes) {
        assert(n.color == red);
    }

    r.widget->SetActiveTool(ToolId::LineworkEraser);
    r.Click(128, 80);
    assert(r.Model().FindStroke(upper) == nullptr);
    assert(r.Model().FindStroke(lower) != nullptr);
}

// Duas retas de 4 nós cada (y = 80 e y = 180), nós em x = 40, 90, 140, 190.
static void DrawTwoLines(Rig& r) {
    r.widget->SetActiveTool(ToolId::LineworkLine);
    for (const double y : {80.0, 180.0}) {
        for (const double x : {40.0, 90.0, 140.0, 190.0}) {
            r.Click(x, y);
        }
        r.Key(Qt::Key_Return);
    }
    assert(r.Model().Strokes().size() == 2);
}


static void TestEraserBySegment() {
    std::cout << "[Teste 5b] Borracha por trecho: corta o traço clicado em dois; desfazer junta..." << std::endl;
    Rig r;
    DrawTwoLines(r);
    const SparseGrid before = r.linework->Grid();
    r.widget->SetLineworkEraser({LineworkEraserMode::Segment});
    r.widget->SetActiveTool(ToolId::LineworkEraser);
    r.Click(115, 80);
    assert(r.Model().Strokes().size() == 3);
    const auto& grid = r.linework->Grid();
    assert(grid.GetPixel(115, 80).a == 0 && grid.GetPixel(60, 80).a > 0 && grid.GetPixel(170, 80).a > 0);
    assert(PixelsMatchModel(r));
    r.widget->Undo();
    assert(r.Model().Strokes().size() == 2 && SameGrid(r.linework->Grid(), before));
    r.widget->Redo();
    assert(r.Model().Strokes().size() == 3);
    r.Drag(Vec2(50, 80), Vec2(180, 80), 40);   // varrer apaga o resto da linha, num passo só
    assert(r.Model().Strokes().size() == 1);
    r.widget->Undo();
    assert(r.Model().Strokes().size() == 3 && PixelsMatchModel(r));
}

// Duas retas que se cruzam em (128, 128): a de baixo na horizontal, a de cima na vertical.
static void DrawCross(Rig& r) {
    r.widget->SetActiveTool(ToolId::LineworkLine);
    r.Click(40, 128);
    r.Click(216, 128);
    r.Key(Qt::Key_Return);
    r.Click(128, 40);
    r.Click(128, 216);
    r.Key(Qt::Key_Return);
}

static void TestEraserUnderCursor() {
    std::cout << "[Teste 5b2] Borracha só onde passar: apaga no meio do trecho, na altura certa; um passo..." << std::endl;
    Rig r;
    DrawCross(r);
    const LineworkStrokeId low = r.Model().Strokes()[0].id;
    const LineworkStrokeId high = r.Model().Strokes()[1].id;
    const SparseGrid before = r.linework->Grid();
    const size_t steps = r.widget->History().UndoSteps();
    r.widget->SetLineworkEraser({LineworkEraserMode::UnderCursor, 20});
    r.widget->SetActiveTool(ToolId::LineworkEraser);
    r.Drag(Vec2(70, 110), Vec2(70, 146));   // atravessa a horizontal
    const auto& grid = r.linework->Grid();
    assert(grid.GetPixel(70, 128).a == 0 && grid.GetPixel(63, 128).a == 0 && grid.GetPixel(77, 128).a == 0);
    assert(grid.GetPixel(55, 128).a > 0 && grid.GetPixel(85, 128).a > 0);
    assert(r.Model().Strokes().size() == 3 && r.Model().Strokes()[0].id == low && r.Model().Strokes()[2].id == high);
    assert(r.widget->History().UndoSteps() == steps + 1 && PixelsMatchModel(r));
    r.widget->Undo();
    assert(r.Model().Strokes().size() == 2 && SameGrid(r.linework->Grid(), before));
    r.widget->Redo();
    assert(r.Model().Strokes().size() == 3 && PixelsMatchModel(r));

    // Vai e volta sobre a mesma linha, com repintura no meio: não sobram farelos.
    r.Mouse(QEvent::MouseButtonPress, r.Screen(100, 128), Qt::LeftButton);
    for (const double x : {150.0, 100.0, 190.0, 110.0}) {
        r.Mouse(QEvent::MouseMove, r.Screen(x, 128), Qt::LeftButton);
        r.widget->grab();
    }
    r.Mouse(QEvent::MouseButtonRelease, r.Screen(110, 128), Qt::NoButton);
    assert(r.Model().Strokes().size() == 5 && PixelsMatchModel(r));   // 3 da horizontal, 2 da vertical
    assert(grid.GetPixel(150, 128).a == 0 && grid.GetPixel(210, 128).a > 0);

    // Esc no meio: volta tudo.
    const SparseGrid placed = r.linework->Grid();
    r.Mouse(QEvent::MouseButtonPress, r.Screen(128, 60), Qt::LeftButton);
    r.widget->grab();
    assert(grid.GetPixel(128, 60).a == 0);
    r.Key(Qt::Key_Escape);
    assert(SameGrid(r.linework->Grid(), placed) && r.Model().Strokes().size() == 5);
}

static void TestCtrlSwapsEraser() {
    std::cout << "[Teste 5b5] Ctrl troca o modo da borracha só naquele gesto..." << std::endl;
    Rig r;
    DrawTwoLines(r);
    r.widget->SetActiveTool(ToolId::LineworkEraser);
    r.Click(115, 80, Qt::ControlModifier);   // traço inteiro + Ctrl: só onde passar
    assert(r.Model().Strokes().size() == 3 && PixelsMatchModel(r));
    r.widget->Undo();
    // Soltar o Ctrl no meio não muda o modo do gesto.
    r.Mouse(QEvent::MouseButtonPress, r.Screen(100, 80), Qt::LeftButton, Qt::ControlModifier);
    r.Mouse(QEvent::MouseMove, r.Screen(120, 80), Qt::LeftButton);
    r.Mouse(QEvent::MouseButtonRelease, r.Screen(120, 80), Qt::NoButton);
    assert(r.Model().Strokes().size() == 3);
    r.widget->Undo();
    r.widget->SetLineworkEraser({LineworkEraserMode::UnderCursor});
    r.Click(115, 80, Qt::ControlModifier);   // só onde passar + Ctrl: traço inteiro
    assert(r.Model().Strokes().size() == 1);
    r.Click(115, 180);   // sem o Ctrl, o modo do painel continua valendo
    assert(r.Model().Strokes().size() == 2 && PixelsMatchModel(r));
}

static void TestEditOnTheLine() {
    std::cout << "[Teste 5b3] Edit na linha: puxar cria um nó, Shift move o traço, Ctrl corta..." << std::endl;
    Rig r;
    DrawCross(r);
    const LineworkStrokeId low = r.Model().Strokes()[0].id;
    const LineworkStrokeId high = r.Model().Strokes()[1].id;
    const SparseGrid before = r.linework->Grid();
    r.widget->SetActiveTool(ToolId::LineworkEdit);
    r.Drag(Vec2(80, 128), Vec2(80, 160));
    const auto pulled = r.Model().FindStroke(low)->nodes;
    assert(pulled.size() == 3 && std::abs(pulled[1].position.x - 80) < 1.5 && std::abs(pulled[1].position.y - 160) < 1.5);
    assert(pulled[0].position.y == r.Model().FindStroke(low)->nodes[2].position.y && PixelsMatchModel(r));
    r.widget->Undo();   // nó e puxão: um passo só
    assert(SameGrid(r.linework->Grid(), before));
    r.Click(80, 128);   // só o clique: o nó entra sem mudar o desenho
    assert(r.Model().FindStroke(low)->nodes.size() == 3);
    r.Click(80, 128, Qt::ControlModifier);   // e sai
    assert(r.Model().FindStroke(low)->nodes.size() == 2);

    const Vec2 start = r.Model().FindStroke(high)->nodes[0].position;
    r.Drag(Vec2(128, 80), Vec2(148, 90), 12, Qt::ShiftModifier);
    const auto& moved = r.Model().FindStroke(high)->nodes;
    assert(moved.size() == 2 && std::abs(moved[0].position.x - start.x - 20) < 1.5);
    assert(std::abs(moved[0].position.y - start.y - 10) < 1.5 && PixelsMatchModel(r));
    r.widget->Undo();

    r.Click(80, 128, Qt::ControlModifier);
    const auto& strokes = r.Model().Strokes();
    assert(strokes.size() == 3 && strokes[0].id == low && strokes[2].id == high);
    assert(std::abs(strokes[0].nodes.back().position.x - 80) < 1.5);
    assert(strokes[1].nodes.front().position.x == strokes[0].nodes.back().position.x && PixelsMatchModel(r));
    r.widget->Undo();
    assert(r.Model().Strokes().size() == 2);
    r.Click(200, 200);   // no vazio não faz nada
    assert(r.Model().FindStroke(low)->nodes.size() == 2 && r.Model().FindStroke(high)->nodes.size() == 2);

    if (const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS"); !folder.isEmpty()) {
        r.Mouse(QEvent::MouseMove, r.Screen(80, 128), Qt::NoButton);
        r.widget->grab().save(folder + "/linework_no_na_linha.png");
        r.Key(Qt::Key_Control);
        r.widget->grab().save(folder + "/linework_corte.png");
    }
}

static void TestEraserOptions() {
    std::cout << "[Teste 5b4] Painel: o que a borracha apaga e o tamanho dela chegam ao canvas..." << std::endl;
    ToolPanelWidget panel;
    LineworkEraserMode mode = LineworkEraserMode::WholeStroke;
    int size = 0;
    int changes = 0;
    QObject::connect(&panel, &ToolPanelWidget::lineworkEraserChanged, [&](const LineworkEraserSettings& eraser) {
        mode = eraser.mode;
        size = eraser.size_px;
        ++changes;
    });
    auto* combo = panel.findChild<QComboBox*>("lineworkEraserMode");
    auto* slider = panel.findChild<QSlider*>("lineworkEraserSize");
    auto* row = panel.findChild<QWidget*>("lineworkEraserSizeRow");
    assert(combo && slider && row && combo->currentData().toInt() == static_cast<int>(LineworkEraserMode::WholeStroke));
    assert(row->isHidden());
    combo->setCurrentIndex(combo->findData(static_cast<int>(LineworkEraserMode::UnderCursor)));
    assert(mode == LineworkEraserMode::UnderCursor && size == kLineworkDefaultEraserSizePx);
    assert(!row->isHidden());
    slider->setValue(33);
    assert(size == 33);

    const int before = changes;   // mostrar a escolha salva não conta como mudança da pessoa
    panel.SetLineworkEraser({LineworkEraserMode::WholeStroke, 50});
    assert(changes == before && slider->value() == 50 && row->isHidden());
    panel.SetLineworkEraser({LineworkEraserMode::UnderCursor, 7});
    assert(changes == before && slider->value() == 7 && !row->isHidden());
}

static void TestMoveLinework() {
    std::cout << "[Teste 5c] Mover e setas levam os nós; um passo de desfazer; pixels = modelo..." << std::endl;
    Rig r;
    DrawTwoLines(r);
    const SparseGrid before = r.linework->Grid();
    const LineworkStrokeId first = r.Model().Strokes()[0].id;
    const auto node = [&]() { return r.Model().FindStroke(first)->nodes[0].position; };
    const Vec2 start = node();
    r.widget->SetActiveTool(ToolId::Move);
    r.Drag(Vec2(100, 100), Vec2(120, 130));
    const Vec2 moved = node();
    assert(std::abs(moved.x - start.x - 20) < 1.5 && std::abs(moved.y - start.y - 30) < 1.5);
    assert(r.Model().FindStroke(first)->nodes[0].weight == kLineworkDefaultToolWeightPx);
    assert(PixelsMatchModel(r));
    const size_t steps = r.widget->History().UndoSteps();
    r.widget->MoveActiveLayer(1, 0);
    r.widget->MoveActiveLayer(1, 0);
    r.widget->MoveActiveLayer(0, 1);
    assert(std::abs(node().x - moved.x - 2) < 1e-9 && std::abs(node().y - moved.y - 1) < 1e-9);
    assert(r.widget->History().UndoSteps() == steps + 1);   // toques seguidos: um passo
    r.widget->Undo();
    assert(std::abs(node().x - moved.x) < 1e-9 && std::abs(node().y - moved.y) < 1e-9 && PixelsMatchModel(r));
    r.widget->Undo();
    assert(node().x == start.x && SameGrid(r.linework->Grid(), before));
    r.widget->Redo();
    assert(node().x == moved.x && PixelsMatchModel(r));

    // Esc no meio do arraste: nada mudou.
    const SparseGrid placed = r.linework->Grid();
    r.Mouse(QEvent::MouseButtonPress, r.Screen(100, 100), Qt::LeftButton);
    r.Mouse(QEvent::MouseMove, r.Screen(140, 100), Qt::LeftButton);
    QApplication::processEvents();
    r.Key(Qt::Key_Escape);
    assert(node().x == moved.x && SameGrid(r.linework->Grid(), placed));
}

static void TestTransformLinework() {
    std::cout << "[Teste 5d] Ctrl+T: nós e espessura seguem o quadro; seleção escolhe os traços..." << std::endl;
    Rig r;
    DrawTwoLines(r);
    const SparseGrid before = r.linework->Grid();
    const LineworkStrokeId upper = r.Model().Strokes()[0].id;
    const LineworkStrokeId lower = r.Model().Strokes()[1].id;
    r.widget->SetActiveTool(ToolId::LineworkEdit);   // com a ferramenta de nó na mão também vale
    r.widget->StartTransform();
    assert(r.widget->IsTransformActive() && r.linework->Grid().ActiveTileCount() == 0);
    r.widget->CancelTransform();
    assert(SameGrid(r.linework->Grid(), before));

    // Dobra o tamanho arrastando o canto (Shift = proporção): a espessura dobra junto.
    r.widget->StartTransform();
    const RectI box = before.ContentBounds();
    const QPointF corner = r.Screen(box.x1, box.y1);
    const QPointF target = r.Screen(box.x1 + box.Width(), box.y1 + box.Height());
    r.Mouse(QEvent::MouseButtonPress, corner, Qt::LeftButton, Qt::ShiftModifier);
    r.Mouse(QEvent::MouseMove, target, Qt::LeftButton, Qt::ShiftModifier);
    r.Mouse(QEvent::MouseButtonRelease, target, Qt::NoButton, Qt::ShiftModifier);
    r.widget->ConfirmTransform();
    const ControlNode& grown = r.Model().FindStroke(lower)->nodes[3];
    assert(std::abs(grown.weight - 2 * kLineworkDefaultToolWeightPx) < 0.2);
    assert(std::abs(grown.position.x - (box.x0 + 2 * (190 - box.x0))) < 3);
    assert(PixelsMatchModel(r));
    r.widget->Undo();
    assert(SameGrid(r.linework->Grid(), before) && r.Model().FindStroke(lower)->nodes[3].weight == kLineworkDefaultToolWeightPx);

    // Com seleção: só o traço que tem nó dentro dela, inteiro; o outro fica.
    r.canvas->GetSelection().SelectRect(RectI(30, 60, 60, 100));
    r.widget->StartTransform();
    assert(r.linework->Grid().GetPixel(115, 80).a == 0 && r.linework->Grid().GetPixel(115, 180).a > 0);
    r.Key(Qt::Key_Down);
    r.widget->ConfirmTransform();
    assert(std::abs(r.Model().FindStroke(upper)->nodes[3].position.y - 81) < 1.5);
    assert(r.Model().FindStroke(lower)->nodes[3].position.y < 181.5 && PixelsMatchModel(r));
    r.widget->Undo();
    assert(SameGrid(r.linework->Grid(), before));
}

static void TestTransformKeepsCutCurve() {
    std::cout << "[Teste 5d2] Ctrl+T num traço cortado: a curva inteira segue o quadro..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkCurve);
    for (const Vec2 p : {Vec2(40, 60), Vec2(90, 150), Vec2(150, 50), Vec2(190, 120)}) {
        r.Click(p.x, p.y);
    }
    r.Key(Qt::Key_Return);
    const Vec2 at = SampleAt(r.Model().Strokes()[0], 1.4).position;
    r.widget->SetActiveTool(ToolId::LineworkEdit);
    r.Click(at.x, at.y, Qt::ControlModifier);
    assert(r.Model().Strokes().size() == 2);
    const LineworkStroke before = r.Model().Strokes()[1];
    assert(before.nodes[0].tangent_out);
    r.widget->StartTransform();
    const RectI box = r.Model().TotalBounds();
    const QPointF corner = r.Screen(r.linework->Linework()->TotalBounds().x1, box.y1);
    r.Mouse(QEvent::MouseButtonPress, corner, Qt::LeftButton);
    r.Mouse(QEvent::MouseMove, corner + QPointF(40, 15), Qt::LeftButton);
    r.Mouse(QEvent::MouseButtonRelease, corner + QPointF(40, 15), Qt::NoButton);
    r.widget->ConfirmTransform();
    const LineworkStroke& after = r.Model().Strokes()[1];
    const Vec2 a = before.nodes[0].position;
    const Vec2 b = before.nodes[2].position;
    const Vec2 a2 = after.nodes[0].position;
    const Vec2 b2 = after.nodes[2].position;
    const Vec2 scale((b2.x - a2.x) / (b.x - a.x), (b2.y - a2.y) / (b.y - a.y));
    assert(scale.x > 1.05);
    for (const double param : {0.3, 0.7, 1.5}) {
        const Vec2 old = SampleAt(before, param).position;
        const Vec2 expected(a2.x + (old.x - a.x) * scale.x, a2.y + (old.y - a.y) * scale.y);
        assert((SampleAt(after, param).position - expected).Length() < 1e-6);
    }
    assert(PixelsMatchModel(r));
}

static void TestFolderCarriesLinework() {
    std::cout << "[Teste 5e] Mover e transformar a pasta leva raster e Linework juntos..." << std::endl;
    Rig r;
    DrawTwoLines(r);
    Layer* paint = r.canvas->GetLayer(0);
    paint->Grid().SetPixel(60, 120, Color32(10, 20, 30, 255));
    Layer* folder = r.canvas->AddFolder("Pasta").get();
    paint->SetParentFolderId(folder->Id());
    r.linework->SetParentFolderId(folder->Id());
    r.canvas->SetActiveLayerIndex(static_cast<size_t>(r.canvas->FindLayerIndexById(folder->Id())));
    const SparseGrid before = r.linework->Grid();
    const double y = r.Model().Strokes()[0].nodes[0].position.y;
    r.widget->MoveActiveLayer(0, 5);
    assert(paint->Grid().GetPixel(60, 125).a == 255);
    assert(r.Model().Strokes()[0].nodes[0].position.y == y + 5 && PixelsMatchModel(r));
    r.widget->Undo();
    r.widget->StartTransform();
    r.widget->SetActiveTool(ToolId::Move);   // trocar de ferramenta confirma, sem ter mexido
    assert(!r.widget->IsTransformActive());
    assert(std::abs(r.Model().Strokes()[0].nodes[0].position.y - y) < 1e-6);
    assert(paint->Grid().GetPixel(60, 120).a == 255 && PixelsMatchModel(r));
    r.widget->Undo();
    assert(SameGrid(r.linework->Grid(), before));
}

static void TestCropTranslatesNodesAndUndoRestoresModel() {
    std::cout << "[Teste 6] Crop traduz os nós; Undo/Redo restauram modelo E pixels..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::LineworkPen);
    r.Drag(Vec2(150, 150), Vec2(230, 200));
    const LineworkModel& model_before = *r.linework->Linework();
    assert(!model_before.Empty());
    const Vec2 node_before = model_before.Strokes()[0].nodes[0].position;
    const int layer_id = r.linework->Id();

    CanvasSelectionHandler::CropCanvas(*r.widget, RectI(100, 100, kCanvasSize, kCanvasSize));
    assert(r.canvas->Width() == kCanvasSize - 100);
    assert(r.canvas->Height() == kCanvasSize - 100);

    LineworkModel* after = r.canvas->FindLayerById(layer_id)->Linework();
    assert(after && after->Strokes().size() == model_before.Strokes().size());
    const Vec2 node_after = after->Strokes()[0].nodes[0].position;
    assert(std::abs(node_after.x - (node_before.x - 100)) < 1e-9);
    assert(std::abs(node_after.y - (node_before.y - 100)) < 1e-9);

    // Pixels derivados do modelo, recortados pelo canvas novo
    SparseGrid expected;
    RasterizeLineworkInCanvas(*after, expected, r.canvas->Width(), r.canvas->Height());
    assert(SameGrid(r.canvas->FindLayerById(layer_id)->Grid(), expected));

    r.widget->Undo();
    assert(r.canvas->Width() == kCanvasSize);
    LineworkModel* undone = r.canvas->FindLayerById(layer_id)->Linework();
    assert(undone);
    assert(std::abs(undone->Strokes()[0].nodes[0].position.x - node_before.x) < 1e-9);
    assert(SameGrid(r.canvas->FindLayerById(layer_id)->Grid(),
                    [&]() { SparseGrid g; RasterizeLineworkInCanvas(*undone, g, kCanvasSize, kCanvasSize); return g; }()));

    r.widget->Redo();
    assert(r.canvas->Width() == kCanvasSize - 100);
    assert(std::abs(r.canvas->FindLayerById(layer_id)->Linework()->Strokes()[0].nodes[0].position.x -
                   (node_before.x - 100)) < 1e-9);
}

static void TestToolPanelModeSwitch() {
    std::cout << "[Teste 7] Paleta troca para Linework e volta à ferramenta raster; E alterna a borracha..." << std::endl;
    ToolPanelWidget panel;
    panel.SelectTool(ToolId::Brush);
    panel.SetLayerMode(LayerType::VectorLinework);
    assert(panel.IsVectorMode());
    assert(panel.CurrentToolId() == ToolId::LineworkPen);
    panel.ToggleEraser();
    assert(panel.CurrentToolId() == ToolId::LineworkEraser);
    panel.ToggleEraser();
    assert(panel.CurrentToolId() == ToolId::LineworkPen);
    panel.SelectTool(ToolId::LineworkCurve);
    panel.SetLayerMode(LayerType::Raster);
    assert(!panel.IsVectorMode());
    assert(panel.CurrentToolId() == ToolId::Brush);
    panel.SetLayerMode(LayerType::VectorLinework);
    assert(panel.CurrentToolId() == ToolId::LineworkCurve);   // lembra a última vetorial

    // Ferramenta vetorial restaurada de sessão anterior com camada raster ativa: corrige mesmo
    // sem mudança de modo (o painel de camadas reavisa o tipo a cada RefreshList).
    ToolPanelWidget restored;
    restored.SelectTool(ToolId::LineworkEdit);
    restored.SetLayerMode(LayerType::Raster);
    assert(!IsLineworkTool(restored.CurrentToolId()));
}

static void TestLayerPanelSignalsActiveType() {
    std::cout << "[Teste 8] Painel de camadas avisa o tipo da camada ativa ao clicar..." << std::endl;
    auto canvas = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    canvas->AddLayer("Linhas", LayerType::VectorLinework);
    LayerPanelWidget panel(canvas);
    LayerType last = LayerType::Folder;
    int emitted = 0;
    QObject::connect(&panel, &LayerPanelWidget::activeLayerTypeChanged, [&](LayerType t) {
        last = t;
        ++emitted;
    });
    const size_t raster_idx = 0;
    const size_t vector_idx = static_cast<size_t>(canvas->LayerCount() - 1);
    assert(canvas->GetLayer(raster_idx)->Type() == LayerType::Raster);
    panel.HandleLayerClick(raster_idx, Qt::NoModifier);
    assert(last == LayerType::Raster);
    panel.HandleLayerClick(vector_idx, Qt::NoModifier);
    assert(last == LayerType::VectorLinework);
    assert(emitted >= 2);
}

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);

    TestPenCreatesStrokeAndUndo();
    TestRasterToolsDoNotWrite();
    TestCurveAndLine();
    TestUndoDuringCurveRemovesLastNode();
    TestPenDoubleTap();
    TestPullAndClose();
    TestCurveHandles();
    TestEditAndPressure();
    TestWeightColorEraser();
    TestEraserBySegment();
    TestEraserUnderCursor();
    TestCtrlSwapsEraser();
    TestEditOnTheLine();
    TestEraserOptions();
    TestMoveLinework();
    TestTransformLinework();
    TestTransformKeepsCutCurve();
    TestFolderCarriesLinework();
    TestCropTranslatesNodesAndUndoRestoresModel();
    TestToolPanelModeSwitch();
    TestLayerPanelSignalsActiveType();
    std::cout << "LineworkUi: todos os testes passaram." << std::endl;
    return 0;
}
