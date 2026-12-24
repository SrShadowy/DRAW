#pragma once

// Peças dos testes da fila do traço pesado: o canvas observado, a entrega de eventos como os do
// sistema e o mesmo traço feito direto no motor.
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_stroke_queue.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QWindow>
#include <cassert>
#include <memory>
#include <string>
#include <vector>

// Entrega um evento de mouse como o sistema entrega (QEvent::spontaneous), na hora. É a função
// que o QtTest usa; o QtGui a exporta.
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow* window, const QPointF& local, const QPointF& global,
                                      Qt::MouseButtons state, Qt::MouseButton button, QEvent::Type type,
                                      Qt::KeyboardModifiers mods, int timestamp);

namespace DrawTest::StrokeQueue {

using namespace Draw;
using namespace DrawTest::HeavyStroke;

inline constexpr int kEventStepMs = 8;    // intervalo entre eventos da caneta, no relógio do evento
inline constexpr double kShortReach = 0.25;   // um quarto do risco: ainda são vários carimbos gigantes
inline constexpr int kWaitMs = 120000;

template <typename Condition>
bool WaitUntil(Condition&& condition) {
    return DrawTest::WaitFor(condition, kWaitMs);
}

inline BrushParams OilReal(double size_px) {
    return PresetAt(kOilRealId, size_px);
}

// O canvas de verdade, anotando quando cada repintura termina e a ordem do que a sala e o teclado veem.
class WatchedCanvas : public CanvasWidget {
public:
    using CanvasWidget::CanvasWidget;
    std::vector<Clock::time_point> paints;
    std::string order;   // B = começo do traço, p = ponto, E = fim, K = tecla

protected:
    void paintEvent(QPaintEvent* event) override {
        CanvasWidget::paintEvent(event);
        paints.push_back(Clock::now());
    }
    void keyPressEvent(QKeyEvent* event) override {
        order += 'K';
        CanvasWidget::keyPressEvent(event);
    }
};

struct StrokeView {
    BrushEngine engine;
    Renderer renderer;
    WatchedCanvas widget;
    int clock_ms = 0;   // relógio dos eventos
    double last_point_ms = -1.0;   // relógio do último ponto que a sala viu

    StrokeView(const std::shared_ptr<Canvas>& canvas, const BrushParams& params)
        : widget(canvas, engine, renderer) {
        widget.resize(kWidgetW, kWidgetH);
        widget.show();
        const bool exposed = WaitUntil([this]() {
            return widget.windowHandle() && widget.windowHandle()->isExposed();
        });
        assert(exposed);
        (void)exposed;
        widget.SetActiveTool(ToolId::Pen);
        engine.SetParams(params);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        widget.SetZoom(kFitZoom);
        widget.RecompositeAll();
        QApplication::processEvents();

        CanvasWidget::CoopEditHooks hooks;
        hooks.stroke_begin = [this](int, const BrushParams&, Color32, const StrokePoint&) { widget.order += 'B'; };
        // O tique do alcance repete para a sala o último ponto cru, idêntico; quantos vêm depende da
        // velocidade da máquina. Só ponto novo entra na ordem.
        hooks.stroke_point = [this](const StrokePoint& point) {
            if (point.timestamp != last_point_ms) {
                widget.order += 'p';
            }
            last_point_ms = point.timestamp;
        };
        hooks.stroke_end = [this](int, const std::unordered_map<uint64_t, TilePtr>&) { widget.order += 'E'; };
        widget.SetCoopEditHooks(hooks);
    }

    void System(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        clock_ms += kEventStepMs;
        qt_handleMouseEvent(widget.windowHandle(), pos, widget.mapToGlobal(pos), buttons, Qt::LeftButton, type,
                            Qt::NoModifier, clock_ms);
    }
};

// Um traço como o motor o recebe: os pontos e o relógio de cada um.
using EnginePoints = std::vector<StrokePoint>;

// Aperta, move `events` vezes e, se `release`, solta: tudo de uma vez, como a fila do sistema
// entrega quando a janela está ocupada. `reach` é a parte do risco percorrida (os casos que só
// conferem a ordem usam um trecho curto). Devolve os pontos como o motor os vê.
inline EnginePoints SendStroke(StrokeView& view, int events, int sweeps, bool release, double reach = 1.0) {
    EnginePoints points;
    for (int i = 0; i <= events; ++i) {
        const QPointF pos = SweepPoint(reach * i / events, sweeps);
        view.System(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, pos, Qt::LeftButton);
        points.emplace_back(view.widget.MapScreenToCanvas(pos), 1.0, 0.0, 0.0, static_cast<double>(view.clock_ms));
    }
    if (release) {
        view.System(QEvent::MouseButtonRelease, SweepPoint(reach, sweeps), Qt::NoButton);
    }
    return points;
}

// Os mesmos traços direto no motor, sem janela nem fila.
inline uint64_t EngineOnlyHash(const BrushParams& params, const std::vector<EnginePoints>& strokes,
                        int stabilizer_level = 0) {
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetStabilizerLevel(stabilizer_level);
    engine.SetActiveColor(Color32(230, 40, 40, 255));
    for (const EnginePoints& points : strokes) {
        engine.BeginStroke(*canvas, points.front());
        for (size_t i = 1; i < points.size(); ++i) {
            engine.UpdateStroke(*canvas, points[i]);
        }
        engine.EndStroke(*canvas);
    }
    return TestHash::HashCanvasPixels(*canvas);
}

inline bool StrokeDone(const StrokeView& view) {
    return CanvasStrokeQueue::PendingCount(view.widget) == 0 && !view.engine.IsInStroke();
}

inline std::string StrokeOrder(int events) {
    return "B" + std::string(static_cast<size_t>(events), 'p') + "E";
}

} // namespace DrawTest::StrokeQueue
