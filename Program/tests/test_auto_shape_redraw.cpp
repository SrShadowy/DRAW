// Forma automática com pincel gigante: o redesenho é pintado em fatias, com a janela atendendo o laço
// de eventos entre elas. O documento e o histórico têm de ser os do redesenho feito de uma vez.
#include "../src/ui/canvas/canvas_auto_shape_redraw.hpp"
#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "stroke_queue_fixture.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <cassert>
#include <iostream>
#include <memory>

using namespace Draw;
using namespace DrawTest::StrokeQueue;

namespace {

constexpr int kEvents = 8;
constexpr double kReach = 0.6;
constexpr double kShakePx = 4;   // tremor da mão, para a reta sair diferente do traço
constexpr quint64 kStepMs = 8;
constexpr quint64 kHoldStepMs = kDefaultAutoShapeHoldMs / 2;   // três paradas: mais que o tempo de segurar
constexpr int kHoldEvents = 3;

void Send(StrokeView& view, QEvent::Type type, QPointF pos, Qt::MouseButton button, Qt::MouseButtons buttons,
          quint64 ms) {
    QMouseEvent ev(type, pos, pos, button, buttons, Qt::NoModifier);
    ev.setTimestamp(ms);
    QApplication::sendEvent(&view.widget, &ev);
}

void SendKey(StrokeView& view, QEvent::Type type, int key) {
    QKeyEvent ev(type, key, Qt::NoModifier);
    QApplication::sendEvent(&view.widget, &ev);
}

// Ponto `i` da reta à mão.
QPointF LinePoint(int i) {
    return SweepPoint(kReach * i / kEvents, 1) + QPointF(0, i % 2 == 0 ? 0 : kShakePx);
}

// Uma reta à mão com o Óleo Real de 5000 px, segurada no fim. Quem chama solta.
struct HeldLine {
    std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view{canvas, OilReal(kMaxBrushSizePx)};
    uint64_t before = TestHash::HashCanvasPixels(*canvas);
    size_t steps_before = view.widget.History().UndoSteps();
    quint64 clock = 0;
    QPointF pos;

    explicit HeldLine(bool sliced) {
        InputSettings input = view.widget.GetInputSettings();
        input.stroke_queue = sliced;
        view.widget.SetInputSettings(input);
        for (int i = 0; i <= kEvents; ++i) {
            pos = LinePoint(i);
            Send(view, i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, pos, Qt::LeftButton, Qt::LeftButton,
                 clock += kStepMs);
        }
        for (int i = 0; i < kHoldEvents; ++i) {
            Send(view, QEvent::MouseMove, pos, Qt::LeftButton, Qt::LeftButton, clock += kHoldStepMs);
        }
    }
    void Release() {
        Send(view, QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton, clock += kStepMs);
    }
    bool Redrawing() const { return CanvasAutoShapeRedraw::Active(view.widget); }
    uint64_t Hash() const { return TestHash::HashCanvasPixels(*canvas); }
    size_t NewSteps() { return view.widget.History().UndoSteps() - steps_before; }
};

// [1] De uma vez (opção desligada): a referência. Devolve os pixels da forma e os do traço à mão.
struct Reference {
    uint64_t shape = 0;
    uint64_t freehand = 0;
};

Reference DrawAtOnce() {
    HeldLine line(false);
    const Clock::time_point begin = Clock::now();
    line.Release();
    std::cout << "  de uma vez: a janela para " << MsBetween(begin, Clock::now()) << " ms ao soltar" << std::endl;
    assert(!line.Redrawing() && !line.view.engine.IsInStroke());
    assert(line.NewSteps() == 2);
    Reference reference;
    reference.shape = line.Hash();
    line.view.widget.Undo();
    reference.freehand = line.Hash();
    assert(reference.shape != reference.freehand && reference.freehand != line.before);
    return reference;
}

// [2] Em fatias: mesmo documento e mesmo histórico, com o laço de eventos rodando no meio.
void TestSlicedMatches(const Reference& reference) {
    constexpr int kProbeMs = 5;
    constexpr int kMinLoopTurns = 3;
    HeldLine line(true);
    int finished = 0;
    QObject::connect(&line.view.widget, &CanvasWidget::strokeFinished, [&finished]() { ++finished; });
    const Clock::time_point begin = Clock::now();
    line.Release();
    const double release_ms = MsBetween(begin, Clock::now());
    assert(line.Redrawing());
    assert(line.NewSteps() == 1);   // o traço à mão; a forma só entra pronta
    assert(line.view.widget.BusyOverlay()->Text().contains(QString::fromUtf8("desenhando")));
    assert(!CanvasStrokeHandler::PenInStroke(line.view.widget) && CanvasStrokeHandler::StrokeBusy(line.view.widget));

    int loop_turns = 0;
    double longest_wait_ms = 0;
    Clock::time_point last = Clock::now();
    QTimer probe;
    probe.callOnTimeout([&]() {
        ++loop_turns;
        longest_wait_ms = std::max(longest_wait_ms, MsBetween(last, Clock::now()));
        last = Clock::now();
    });
    probe.start(kProbeMs);
    const bool done = WaitUntil([&line]() { return !line.Redrawing(); });
    assert(done);
    (void)done;
    probe.stop();
    std::cout << "  em fatias: o soltar volta em " << release_ms << " ms, forma pronta em "
              << MsBetween(begin, Clock::now()) << " ms, janela atendida " << loop_turns
              << " vezes, maior espera " << longest_wait_ms << " ms" << std::endl;
    assert(loop_turns >= kMinLoopTurns);
    assert(finished == 2);   // o fim do traço e a forma pronta (miniaturas)
    assert(!line.view.engine.IsInStroke() && line.NewSteps() == 2);
    assert(line.Hash() == reference.shape);
    line.view.widget.Undo();
    assert(line.Hash() == reference.freehand);
    line.view.widget.Undo();
    assert(line.Hash() == line.before);
    line.view.widget.Redo();
    line.view.widget.Redo();
    assert(line.Hash() == reference.shape);
}

// [3] Olhar em volta não para nada: roda, Shift, botão do meio arrastando a vista.
void TestLookingAroundKeepsSlicing(const Reference& reference) {
    HeldLine line(true);
    line.Release();
    assert(line.Redrawing());
    CanvasWidget& widget = line.view.widget;
    const double zoom = widget.ViewportZoom();
    QWheelEvent wheel(line.pos, line.pos, QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false);
    QApplication::sendEvent(&widget, &wheel);
    SendKey(line.view, QEvent::KeyPress, Qt::Key_Shift);
    SendKey(line.view, QEvent::KeyRelease, Qt::Key_Shift);
    const Vec2 pan = widget.ViewportPan();
    Send(line.view, QEvent::MouseButtonPress, line.pos, Qt::MiddleButton, Qt::MiddleButton, line.clock += kStepMs);
    Send(line.view, QEvent::MouseMove, line.pos + QPointF(30, 20), Qt::NoButton, Qt::MiddleButton,
         line.clock += kStepMs);
    Send(line.view, QEvent::MouseButtonRelease, line.pos + QPointF(30, 20), Qt::MiddleButton, Qt::NoButton,
         line.clock += kStepMs);
    assert(line.Redrawing());
    assert(widget.ViewportZoom() != zoom);
    assert((widget.ViewportPan() - pan).Length() > 0);
    const bool done = WaitUntil([&line]() { return !line.Redrawing(); });
    assert(done);
    (void)done;
    assert(line.Hash() == reference.shape);
}

// [4] Qualquer outra entrada espera a forma ficar inteira; desfazer, tecla e trocar de documento.
void TestOtherInputFinishesFirst(const Reference& reference) {
    {
        HeldLine line(true);
        line.Release();
        assert(line.Redrawing());
        SendKey(line.view, QEvent::KeyPress, Qt::Key_F24);
        assert(!line.Redrawing() && line.Hash() == reference.shape && line.NewSteps() == 2);
    }
    {
        HeldLine line(true);
        line.Release();
        assert(line.Redrawing());
        line.view.widget.Undo();
        assert(!line.Redrawing() && line.Hash() == reference.freehand);
    }
    {
        HeldLine line(true);
        const std::shared_ptr<HistoryManager> history = line.view.widget.HistoryShared();
        line.Release();
        assert(line.Redrawing());
        line.view.widget.SetCanvas(std::make_shared<Canvas>(64, 64, 300.0), std::make_shared<HistoryManager>());
        assert(!line.Redrawing() && line.Hash() == reference.shape);
        assert(history->UndoSteps() == line.steps_before + 2);
    }
    {
        // O traço chega do sistema e o soltar ainda está na fila quando vem a tecla: a fila esvazia, e a
        // forma que nasceu dela também termina antes.
        const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
        StrokeView view(canvas, OilReal(kMaxBrushSizePx));
        const size_t steps_before = view.widget.History().UndoSteps();
        QPointF pos;
        for (int i = 0; i <= kEvents; ++i) {
            pos = LinePoint(i);
            view.System(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, pos, Qt::LeftButton);
        }
        view.clock_ms += static_cast<int>(kHoldStepMs) * kHoldEvents;
        view.System(QEvent::MouseButtonRelease, pos, Qt::NoButton);
        assert(CanvasStrokeQueue::PendingCount(view.widget) > 0);
        SendKey(view, QEvent::KeyPress, Qt::Key_F24);
        assert(CanvasStrokeQueue::PendingCount(view.widget) == 0 && !CanvasAutoShapeRedraw::Active(view.widget));
        assert(view.widget.History().UndoSteps() == steps_before + 2);
        assert(TestHash::HashCanvasPixels(*canvas) == reference.shape);
    }
}

// [5] Fechar o canvas no meio não deixa nada apontando para ele.
void TestClosingInTheMiddle() {
    auto line = std::make_unique<HeldLine>(true);
    line->Release();
    assert(line->Redrawing());
    line.reset();
    HeldLine next(true);
    next.Release();
    CanvasStrokeHandler::SettlePendingStroke(next.view.widget);
    assert(!next.Redrawing() && next.NewSteps() == 2);
}

} // namespace

int main(int argc, char** argv) {
    // É o caminho do processador (o carimbo lento): a placa forçada pelo ambiente não vale aqui.
    qunsetenv(Gpu::kStampEnvironmentVariable);
    QApplication app(argc, argv);
    const Reference reference = DrawAtOnce();
    TestSlicedMatches(reference);
    TestLookingAroundKeepsSlicing(reference);
    TestOtherInputFinishesFirst(reference);
    TestClosingInTheMiddle();
    std::cout << "AutoShapeRedraw: todos os testes passaram." << std::endl;
    return 0;
}
