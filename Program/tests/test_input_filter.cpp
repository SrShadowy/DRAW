// F45 — reclamações do Windows Ink: dedo e palma pintavam (o toque recusado virava clique de mouse)
// e a caneta podia chegar repetida como mouse. Aqui: a classificação da origem e, no CanvasWidget
// real, que toque e cópia da caneta não pintam, enquanto mouse e caneta continuam pintando.
// O Wine não reproduz o Windows Ink; o gesto de verdade se confere na máquina Windows.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_input_filter.hpp"
#include "../src/ui/canvas/canvas_snapshot_view.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QTabletEvent>
#include <QTouchEvent>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int kWidgetW = 800;
constexpr int kWidgetH = 600;

struct Devices {
    QPointingDevice touch{"Tela de toque", 101, QInputDevice::DeviceType::TouchScreen,
                          QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position,
                          10, 0};
    QPointingDevice pen{"Caneta", 102, QInputDevice::DeviceType::Stylus,
                        QPointingDevice::PointerType::Pen,
                        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3};
    QPointingDevice trackpad{"Touchpad", 103, QInputDevice::DeviceType::TouchPad,
                             QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position,
                             5, 2};
};

QMouseEvent MouseFrom(const QPointingDevice* device, QEvent::Type type = QEvent::MouseButtonPress) {
    const QPointF p(10, 10);
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    return QMouseEvent(type, p, p, Qt::LeftButton, buttons, Qt::NoModifier, device);
}

// Teste 1 — origem e decisão de descartar, sem janela.
void TestClassification(const Devices& d) {
    std::cout << "[1] origem do evento e descarte..." << std::endl;
    const QMouseEvent mouse = MouseFrom(QPointingDevice::primaryPointingDevice());
    const QMouseEvent touch = MouseFrom(&d.touch);
    const QMouseEvent pen = MouseFrom(&d.pen);
    const QMouseEvent trackpad = MouseFrom(&d.trackpad);

    assert(OriginOf(mouse) == PointerOrigin::Mouse);
    assert(OriginOf(touch) == PointerOrigin::Touch);
    assert(OriginOf(pen) == PointerOrigin::Pen);
    assert(OriginOf(trackpad) == PointerOrigin::Mouse);   // touchpad de notebook é mouse

    assert(!ShouldIgnoreMouse(mouse, false) && !ShouldIgnoreMouse(mouse, true));
    assert(ShouldIgnoreMouse(touch, false) && ShouldIgnoreMouse(touch, true));
    // Caneta como mouse só é cópia depois que a caneta já chegou como tablet.
    assert(!ShouldIgnoreMouse(pen, false));
    assert(ShouldIgnoreMouse(pen, true));
    // Caneta pairando (movimento sem botão) sempre passa: é o que move a bolinha no Windows Ink.
    const QPointF p(10, 10);
    const QMouseEvent pen_hover(QEvent::MouseMove, p, p, Qt::NoButton, Qt::NoButton, Qt::NoModifier, &d.pen);
    const QMouseEvent pen_drag(QEvent::MouseMove, p, p, Qt::NoButton, Qt::LeftButton, Qt::NoModifier, &d.pen);
    assert(!ShouldIgnoreMouse(pen_hover, true));
    assert(ShouldIgnoreMouse(pen_drag, true));
    const QMouseEvent touch_hover(QEvent::MouseMove, p, p, Qt::NoButton, Qt::NoButton, Qt::NoModifier, &d.touch);
    assert(ShouldIgnoreMouse(touch_hover, true));
    assert(!ShouldIgnoreMouse(trackpad, true));

    assert(IsTouchEvent(QEvent::TouchBegin) && IsTouchEvent(QEvent::TouchCancel));
    assert(!IsTouchEvent(QEvent::MouseButtonPress) && !IsTouchEvent(QEvent::TabletPress));
}

struct Fixture {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(400, 300, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;

    Fixture() {
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(kWidgetW, kWidgetH);
        widget->show();
        QApplication::processEvents();
        widget->SetActiveTool(ToolId::Pen);
        BrushParams params = engine.Params();
        params.size = 6;
        engine.SetParams(params);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(20, 20, 20, 255));
    }

    QPointF Screen(Vec2 c) const {
        const Vec2 s = widget->CanvasToScreen(c, Vec2(widget->width() * 0.5, widget->height() * 0.5));
        return QPointF(s.x, s.y);
    }

    void MouseStroke(const QPointingDevice* device, Vec2 a, Vec2 b) {
        const QEvent::Type types[] = {QEvent::MouseButtonPress, QEvent::MouseMove, QEvent::MouseMove,
                                      QEvent::MouseButtonRelease};
        const Vec2 points[] = {a, Vec2((a.x + b.x) * 0.5, (a.y + b.y) * 0.5), b, b};
        for (int i = 0; i < 4; ++i) {
            const QPointF p = Screen(points[i]);
            const Qt::MouseButtons buttons =
                types[i] == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent ev(types[i], p, p, Qt::LeftButton, buttons, Qt::NoModifier, device);
            QApplication::sendEvent(widget.get(), &ev);
        }
        QApplication::processEvents();
    }

    void TabletStroke(const QPointingDevice* pen, Vec2 a, Vec2 b) {
        const QEvent::Type types[] = {QEvent::TabletPress, QEvent::TabletMove, QEvent::TabletRelease};
        const Vec2 points[] = {a, b, b};
        const double pressures[] = {0.8, 0.8, 0.0};
        for (int i = 0; i < 3; ++i) {
            const QPointF p = Screen(points[i]);
            const Qt::MouseButtons buttons =
                types[i] == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton;
            QTabletEvent ev(types[i], pen, p, p, pressures[i], 0.0f, 0.0f, 0.0f, 0.0, 0.0f,
                            Qt::NoModifier, Qt::LeftButton, buttons);
            QApplication::sendEvent(widget.get(), &ev);
        }
        QApplication::processEvents();
    }

    uint64_t Hash() const { return TestHash::HashCanvasPixels(*canvas); }
};

// Teste 2 — no canvas real: toque não pinta nem é recusado (recusado, o Qt o viraria clique);
// mouse e caneta pintam; depois da caneta como tablet, a cópia dela como mouse não pinta.
void TestCanvasIgnoresTouchAndPenCopies(const Devices& d) {
    std::cout << "[2] canvas: toque e copia da caneta nao pintam..." << std::endl;
    Fixture f;
    const uint64_t blank = f.Hash();

    f.MouseStroke(&d.touch, Vec2(40, 40), Vec2(120, 60));
    assert(f.Hash() == blank);

    QEventPoint point(1, QEventPoint::State::Pressed, f.Screen(Vec2(60, 60)), f.Screen(Vec2(60, 60)));
    QTouchEvent touch_begin(QEvent::TouchBegin, &d.touch, Qt::NoModifier, {point});
    QApplication::sendEvent(f.widget.get(), &touch_begin);
    assert(touch_begin.isAccepted());
    QApplication::processEvents();
    assert(f.Hash() == blank);

    // Antes de qualquer tablet, caneta-como-mouse ainda pinta (drivers que só entregam mouse).
    f.MouseStroke(&d.pen, Vec2(40, 200), Vec2(120, 220));
    const uint64_t after_pen_mouse = f.Hash();
    assert(after_pen_mouse != blank);

    f.TabletStroke(&d.pen, Vec2(200, 40), Vec2(300, 80));
    const uint64_t after_tablet = f.Hash();
    assert(after_tablet != after_pen_mouse);

    f.MouseStroke(&d.pen, Vec2(200, 200), Vec2(300, 240));   // cópia: ignorada
    assert(f.Hash() == after_tablet);

    // Pairando depois do tablet: o cursor (bolinha) acompanha e nada é pintado.
    int cursor_moves = 0;
    QPoint last_cursor;
    QObject::connect(f.widget.get(), &CanvasWidget::cursorMoved,
                     [&cursor_moves, &last_cursor](int x, int y, float) {
                         ++cursor_moves;
                         last_cursor = QPoint(x, y);
                     });
    const QPointF hover_at = f.Screen(Vec2(250, 150));
    QMouseEvent hover(QEvent::MouseMove, hover_at, hover_at, Qt::NoButton, Qt::NoButton, Qt::NoModifier, &d.pen);
    QApplication::sendEvent(f.widget.get(), &hover);
    QApplication::processEvents();
    assert(cursor_moves >= 1);
    assert(std::abs(last_cursor.x() - 250) <= 1 && std::abs(last_cursor.y() - 150) <= 1);
    assert(f.Hash() == after_tablet);

    f.MouseStroke(QPointingDevice::primaryPointingDevice(), Vec2(40, 120), Vec2(160, 140));
    assert(f.Hash() != after_tablet);   // o mouse de verdade segue pintando
}

// Teste 3 — a vista de snapshot não troca de documento com palma ou dedo.
void TestSnapshotViewIgnoresTouch(const Devices& d) {
    std::cout << "[3] snapshot: toque nao troca de documento..." << std::endl;
    CanvasSnapshotView view;
    view.resize(200, 150);
    int clicks = 0;
    QObject::connect(&view, &CanvasSnapshotView::clicked, [&clicks] { ++clicks; });

    QMouseEvent touch = MouseFrom(&d.touch);
    QApplication::sendEvent(&view, &touch);
    assert(clicks == 0);

    QMouseEvent mouse = MouseFrom(QPointingDevice::primaryPointingDevice());
    QApplication::sendEvent(&view, &mouse);
    assert(clicks == 1);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const Devices devices;

    TestClassification(devices);
    TestCanvasIgnoresTouchAndPenCopies(devices);
    TestSnapshotViewIgnoresTouch(devices);

    std::cout << "[PASS] InputFilter: all 3 checks passed." << std::endl;
    return 0;
}
