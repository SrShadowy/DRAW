// Caneta e borracha de seleção no canvas real: o traço soma ou tira área da seleção, não pinta a
// camada, vale um passo de desfazer, e no painel só o tamanho aparece.
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int32_t kCanvasSize = 256;
constexpr int kWidgetSize = 420;
constexpr int kDragSteps = 10;
constexpr double kBrushSize = 20;

struct Rig {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;

    Rig() {
        BrushParams params;
        params.size = kBrushSize;
        engine.SetParams(params);
        canvas->GetLayer(0)->Grid().SetPixel(5, 5, Color32(200, 30, 30, 255));
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(kWidgetSize, kWidgetSize);
        widget->show();
        QApplication::processEvents();
    }

    Selection& Sel() { return canvas->GetSelection(); }

    QPointF Screen(double x, double y) const {
        const Vec2 s = widget->CanvasToScreen(Vec2(x, y), Vec2(widget->width() * 0.5, widget->height() * 0.5));
        return QPointF(s.x, s.y);
    }

    void Mouse(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons, Qt::KeyboardModifiers mods) {
        QMouseEvent ev(type, pos, widget->mapToGlobal(pos), Qt::LeftButton, buttons, mods);
        QApplication::sendEvent(widget.get(), &ev);
    }

    void Drag(Vec2 from, Vec2 to, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        Mouse(QEvent::MouseButtonPress, Screen(from.x, from.y), Qt::LeftButton, mods);
        for (int i = 1; i <= kDragSteps; ++i) {
            const double t = static_cast<double>(i) / kDragSteps;
            Mouse(QEvent::MouseMove, Screen(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t),
                  Qt::LeftButton, mods);
        }
        Mouse(QEvent::MouseButtonRelease, Screen(to.x, to.y), Qt::NoButton, mods);
    }
};

void TestPenAddsToSelection() {
    std::cout << "[1] caneta de selecao: o traco vira selecao, nao tinta, com um passo de desfazer..." << std::endl;
    Rig r;
    const uint64_t pixels_before = TestHash::HashCanvasPixels(*r.canvas);
    const size_t steps_before = r.widget->History().UndoSteps();
    r.widget->SetActiveTool(ToolId::SelectPen);

    r.Drag(Vec2(60, 100), Vec2(180, 100));
    assert(r.Sel().HasSelection());
    assert(r.Sel().IsSelected(120, 100) && r.Sel().IsSelected(120, 92) && r.Sel().IsSelected(120, 107));
    assert(!r.Sel().IsSelected(120, 85) && !r.Sel().IsSelected(120, 114));   // espessura = tamanho do pincel
    assert(!r.Sel().IsSelected(120, 180));
    assert(TestHash::HashCanvasPixels(*r.canvas) == pixels_before);          // a camada não foi pintada
    assert(r.widget->History().UndoSteps() == steps_before + 1);

    // Um segundo traço soma: o primeiro continua selecionado.
    r.Drag(Vec2(60, 180), Vec2(180, 180));
    assert(r.Sel().IsSelected(120, 100) && r.Sel().IsSelected(120, 180));
    assert(r.widget->History().UndoSteps() == steps_before + 2);

    r.widget->Undo();
    assert(r.Sel().IsSelected(120, 100) && !r.Sel().IsSelected(120, 180));
    r.widget->Undo();
    assert(!r.Sel().HasSelection());
    r.widget->Redo();
    assert(r.Sel().IsSelected(120, 100));
}

void TestEraserRemovesFromSelection() {
    std::cout << "[2] borracha de selecao tira area; sem selecao, nao faz nada..." << std::endl;
    Rig r;
    r.widget->SetActiveTool(ToolId::SelectEraser);
    const size_t steps_before = r.widget->History().UndoSteps();
    r.Drag(Vec2(60, 100), Vec2(180, 100));
    assert(!r.Sel().HasSelection());                                         // nada a apagar
    assert(r.widget->History().UndoSteps() == steps_before);                 // nem passo no histórico

    r.Sel().SelectRect(RectI(40, 40, 200, 200));
    r.Drag(Vec2(60, 100), Vec2(180, 100));
    assert(r.Sel().HasSelection());
    assert(!r.Sel().IsSelected(120, 100) && r.Sel().IsSelected(120, 60) && r.Sel().IsSelected(120, 150));
    assert(r.widget->History().UndoSteps() == steps_before + 1);
    r.widget->Undo();
    assert(r.Sel().IsSelected(120, 100));
}

void TestPenWithSubtractKey() {
    std::cout << "[3] caneta com a tecla de subtrair (Ctrl) tira, como nas outras ferramentas..." << std::endl;
    Rig r;
    r.Sel().SelectRect(RectI(40, 40, 200, 200));
    r.widget->SetActiveTool(ToolId::SelectPen);
    r.Drag(Vec2(60, 100), Vec2(180, 100), Qt::ControlModifier);
    assert(!r.Sel().IsSelected(120, 100) && r.Sel().IsSelected(120, 60));
}

void TestPanelShowsOnlySize() {
    std::cout << "[4] painel: caneta e borracha de selecao so mostram o tamanho, guardado por ferramenta..." << std::endl;
    ToolPanelWidget panel;
    panel.resize(320, 760);
    panel.show();
    QApplication::processEvents();
    int signals_seen = 0;
    double last_size = 0;
    QObject::connect(&panel, &ToolPanelWidget::paramsChanged, [&](const BrushParams& p) {
        ++signals_seen;
        last_size = p.size;
    });

    panel.SelectTool(ToolId::SelectPen);
    QApplication::processEvents();
    assert(panel.CurrentToolId() == ToolId::SelectPen);
    assert(panel.IsToolPanelRowVisible(BrushParamId::Size));
    assert(!panel.IsToolPanelRowVisible(BrushParamId::Density));
    assert(!panel.IsToolPanelRowVisible(BrushParamId::Hardness));
    assert(panel.CurrentParams().size == kBrushSize);                        // tamanho de fábrica da ferramenta

    panel.SelectTool(ToolId::Pen);                                           // pincel comum: todas as linhas voltam
    QApplication::processEvents();
    assert(panel.IsToolPanelRowVisible(BrushParamId::Density));
    assert(panel.CurrentParams().size != kBrushSize);

    panel.SelectTool(ToolId::SelectEraser);
    QApplication::processEvents();
    assert(!panel.IsToolPanelRowVisible(BrushParamId::Density));
    assert(signals_seen > 0 && last_size == kBrushSize);
}

} // namespace

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    TestPenAddsToSelection();
    TestEraserRemovesFromSelection();
    TestPenWithSubtractKey();
    TestPanelShowsOnlySize();
    std::cout << "SelectionBrushUi: todos os testes passaram." << std::endl;
    return 0;
}
