// Pincelada em segundo plano na janela inteira: o que a pessoa mexe enquanto o traço é calculado. Trocar
// de ferramenta, pincel, cor ou vista, abrir menu, escolher outra camada e escrever num campo não esperam;
// desfazer, item de menu que altera o documento e botão do painel de camadas esperam, com aviso.
#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "../src/ui/layers/layer_list_widgets.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include "heavy_stroke_scene.hpp"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QStandardPaths>
#include <cassert>
#include <functional>
#include <iostream>

using namespace Draw;
using namespace DrawTest::HeavyStroke;

namespace {

constexpr const char* kWorkerEnv = "DRAW_STROKE_WORKER";
constexpr int kPublishTimeoutMs = 60000;

struct Studio {
    StartMain window;
    std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    int clock_ms = 0;

    Studio() {
        window.SettingsStore().ResetToDefaults();
        window.resize(kWidgetW, kWidgetH);
        window.show();
        window.activateWindow();
        View().SetCanvas(canvas, std::make_shared<HistoryManager>());
        window.GetLayerPanelWidget()->SetCanvas(canvas);
        window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        View().SetZoom(kFitZoom);
        QApplication::processEvents();
    }

    CanvasWidget& View() { return *window.GetCanvasWidget(); }
    bool Pending() { return CanvasStrokeHandler::WorkerStrokePending(View()); }

    void Mouse(QWidget& target, QEvent::Type type, QPointF at, Qt::MouseButtons held) {
        QMouseEvent event(type, at, target.mapToGlobal(at), Qt::LeftButton, held, Qt::NoModifier);
        event.setTimestamp(static_cast<quint64>(clock_ms += 8));
        QApplication::sendEvent(&target, &event);
    }
    void Click(QWidget& target, QPointF at) {
        Mouse(target, QEvent::MouseButtonPress, at, Qt::LeftButton);
        Mouse(target, QEvent::MouseButtonRelease, at, Qt::NoButton);
    }
    // Um traço gigante de Óleo Real; com `release` falso a caneta fica na mesa.
    void Stroke(bool release = true) {
        constexpr int kMoves = 24;
        constexpr int kSweeps = 4;   // atravessa a folha: mais de um segundo de cálculo
        window.GetBrushEngine().SetParams(PresetAt(kOilRealId, kMaxBrushSizePx));
        const QPointF corner(View().width() / 4, View().height() / 4);
        const auto at = [&](int i) { return corner + SweepPoint(static_cast<double>(i) / kMoves, kSweeps) / 2; };
        for (int i = 0; i <= kMoves; ++i) {
            Mouse(View(), i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, at(i),
                  Qt::LeftButton);
        }
        if (release) {
            Mouse(View(), QEvent::MouseButtonRelease, at(kMoves), Qt::NoButton);
        }
        assert(Pending());
    }
    void Settle() {
        const bool done = DrawTest::WaitFor([this]() { return !Pending(); }, kPublishTimeoutMs);
        assert(done);
        (void)done;
    }
};

void Key(QWidget& target, int key, Qt::KeyboardModifiers mods = Qt::NoModifier, const QString& text = {}) {
    QKeyEvent press(QEvent::KeyPress, key, mods, text);
    QApplication::sendEvent(&target, &press);
}

double Timed(const std::function<void()>& act) {
    const Clock::time_point begin = Clock::now();
    act();
    return MsBetween(begin, Clock::now());
}

QMenu* MenuWith(StartMain& window, const QAction* item) {
    for (QMenu* menu : window.findChildren<QMenu*>()) {
        if (menu->actions().contains(item)) {
            return menu;
        }
    }
    return nullptr;
}

LayerRowWidget* RowOf(StartMain& window, int layer_index) {
    for (QWidget* widget : window.GetLayerPanelWidget()->findChildren<QWidget*>()) {
        auto* row = dynamic_cast<LayerRowWidget*>(widget);
        if (row && row->layer_idx == layer_index) {
            return row;
        }
    }
    return nullptr;
}

void ClickItem(Studio& s, const char* action_name) {
    auto* item = s.window.findChild<QAction*>(action_name);
    assert(item);
    QMenu* menu = MenuWith(s.window, item);
    assert(menu);
    menu->popup(s.window.mapToGlobal(QPoint(10, 10)));
    assert(s.Pending());   // abrir o menu não espera
    s.Click(*menu, menu->actionGeometry(item).center());
}

void TestHarmlessThingsDoNotWait() {
    std::cout << "[1] ferramenta, pincel, vista, menu, camada e texto não esperam" << std::endl;
    Studio s;
    auto other = std::make_shared<Layer>("Outra", LayerType::Raster);
    other->SetId(s.canvas->NextLayerId());
    s.canvas->InsertLayer(1, other);
    s.canvas->SetActiveLayerIndex(0);
    s.window.GetLayerPanelWidget()->RefreshList();
    QApplication::processEvents();

    s.Stroke();
    const double key_ms = Timed([&]() { Key(s.View(), Qt::Key_B); });
    assert(s.Pending() && s.window.GetToolPanelWidget()->CurrentToolId() == ToolId::Brush);
    Key(s.View(), Qt::Key_BracketRight);
    Key(s.View(), Qt::Key_X);
    assert(s.Pending());

    const bool flipped = s.View().IsHorizontalFlipped();
    const double menu_ms = Timed([&]() { ClickItem(s, "actionEspelharHorizontal"); });
    assert(s.Pending() && s.View().IsHorizontalFlipped() != flipped);

    LayerRowWidget* row = RowOf(s.window, 1);
    assert(row && s.canvas->ActiveLayerIndex() == 0);
    const double layer_ms = Timed([&]() { s.Click(*row, QPointF(row->width() - 4, row->height() / 2)); });
    assert(s.Pending() && s.canvas->ActiveLayerIndex() == 1);

    QLineEdit field(&s.window);
    field.show();
    field.setFocus();
    QApplication::processEvents();
    if (s.Pending() && QApplication::focusWidget() == &field) {
        Key(field, Qt::Key_B, Qt::NoModifier, "b");
        assert(field.text() == "b");
    }
    const uint64_t active_before = other->Grid().ActiveTileCount();
    s.Settle();
    assert(other->Grid().ActiveTileCount() == active_before);   // a tinta entrou na camada em que começou
    assert(s.View().History().UndoSteps() == 1);

    s.canvas->SetActiveLayerIndex(0);
    s.window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    s.Stroke();
    const double wait_ms = Timed([&]() { Key(s.View(), Qt::Key_F24); });   // tecla sem dono: a regra de antes
    assert(!s.Pending());
    std::cout << "  janela parada: tecla de ferramenta " << key_ms << " ms, menu de vista " << menu_ms
              << " ms, escolher camada " << layer_ms << " ms; esperando a pincelada " << wait_ms << " ms" << std::endl;
}

void TestPenDownKeyClosesTheStroke() {
    std::cout << "[2] com a caneta na mesa, trocar de ferramenta encerra o traço sem esperar o cálculo" << std::endl;
    Studio s;
    s.Stroke(false);
    assert(CanvasStrokeHandler::StrokeOpen(s.View()));
    Key(s.View(), Qt::Key_B);
    assert(s.Pending() && !CanvasStrokeHandler::StrokeOpen(s.View()));
    s.Settle();
    assert(s.View().History().UndoSteps() == 1);
}

void TestDocumentCommandsStillWait() {
    std::cout << "[3] o que altera o documento espera, com o aviso na tela" << std::endl;
    Studio s;
    const uint64_t before = TestHash::HashCanvasPixels(*s.canvas);
    s.Stroke();
    ClickItem(s, "actionDesfazer");
    assert(!s.Pending() && TestHash::HashCanvasPixels(*s.canvas) == before);   // saiu a pincelada pendente

    s.Stroke();
    LayerRowWidget* row = RowOf(s.window, 0);
    assert(row);
    QPushButton* eye = nullptr;
    for (QPushButton* button : row->findChildren<QPushButton*>()) {
        if (button != row->pen_btn && button != row->mask_btn) {
            eye = button;
            break;
        }
    }
    assert(eye);
    s.Mouse(*eye, QEvent::MouseButtonPress, QPointF(2, 2), Qt::LeftButton);
    assert(!s.Pending());
    s.Mouse(*eye, QEvent::MouseButtonRelease, QPointF(-50, -50), Qt::NoButton);

    // O aviso foi pintado antes de a janela parar, e some no fim.
    struct NoticeWatch : QObject {
        int shown = 0;
        bool eventFilter(QObject*, QEvent* event) override {
            shown += event->type() == QEvent::Paint;
            return false;
        }
    } watch;
    s.window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    s.Stroke();
    s.View().BusyOverlay()->installEventFilter(&watch);
    const double wait_ms = Timed([&]() { Key(s.View(), Qt::Key_F24); });
    constexpr double kSurelySlowMs = 400;
    assert(wait_ms < kSurelySlowMs || watch.shown > 0);
    assert(!s.Pending() && !s.View().BusyOverlay()->IsBusy());
}

} // namespace

int main(int argc, char** argv) {
    qunsetenv(Gpu::kStampEnvironmentVariable);   // caminho do processador, como no StrokeWorkerUi
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    qputenv(kWorkerEnv, "1");
    TestHarmlessThingsDoNotWait();
    TestPenDownKeyClosesTheStroke();
    TestDocumentCommandsStillWait();
    qunsetenv(kWorkerEnv);
    std::cout << "OK" << std::endl;
    return 0;
}
