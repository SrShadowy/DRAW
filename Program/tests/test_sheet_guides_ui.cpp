// F41h/F41i — réguas, linhas-guia e margens na janela real, por eventos de mouse e de caneta: puxar da régua,
// arrastar, apagar voltando à régua, travar, esconder; travar no meio da folha; guia que vira régua; graduação em qualquer giro; encaixe na seleção, no
// recorte, nas formas, no mover e no Ctrl+T; guias por documento e no canvas destacado; recorte e desfazer;
// diálogo de margens e o de novo canvas. Nada disso muda pixels, histórico ou o "não salvo".
#include "../src/ui/canvas/canvas_guide_handler.hpp"
#include "../src/ui/canvas/canvas_rulers.hpp"
#include "../src/ui/canvas/canvas_sheet_guide_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/canvas/floating_canvas_host.hpp"
#include "../src/ui/dialogs/margin_models.hpp"
#include "../src/ui/dialogs/new_canvas_dialog.hpp"
#include "../src/ui/dialogs/sheet_margins_dialog.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPointingDevice>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabletEvent>
#include <QTimer>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;
using Handler = CanvasSheetGuideHandler;

namespace {

// Larga: no Wine sem tela não há fonte, os painéis dobram de largura, e a folha precisa caber no que sobra.
constexpr int kWindowWidth = 1600;
constexpr int kWindowHeight = 800;
constexpr Color32 kInk{10, 20, 200, 255};

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    ToolPanelWidget& panel;
    CanvasRulers& rulers;

    Window() : canvas(*Init(main).GetCanvasWidget()), panel(*main.GetToolPanelWidget()),
               rulers(*canvas.findChild<CanvasRulers*>()) {
        Action("actionMostrarReguas")->trigger();
        canvas.ZoomReset();
        QApplication::processEvents();
        assert(rulers.IsShown());
    }
    ~Window() {
        panel.SelectTool(ToolId::Pen);
        main.SettingsStore().ResetToDefaults();
    }
    static StartMain& Init(StartMain& window) {
        window.SettingsStore().SetSettings(UserSettings{});
        window.resize(kWindowWidth, kWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();
        window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        QApplication::processEvents();
        return window;
    }
    [[nodiscard]] QAction* Action(const char* name) const {
        auto* action = main.findChild<QAction*>(name);
        assert(action);
        return action;
    }
    [[nodiscard]] const SheetGuides& Guides() const { return Handler::Guides(canvas); }
    [[nodiscard]] QPoint Screen(double x, double y) const {
        const Vec2 at = canvas.CanvasToScreen(Vec2(x, y), Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
        return QPoint(static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y)));
    }
    static void Mouse(QWidget& target, QEvent::Type type, QPointF at) {
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, at, target.mapToGlobal(at), Qt::LeftButton, held, Qt::NoModifier);
        QApplication::sendEvent(&target, &ev);
    }
    static void Pen(QWidget& target, QEvent::Type type, QPointF at) {
        const bool up = type == QEvent::TabletRelease;
        static QPointingDevice pen("Caneta", 411, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                   QInputDevice::Capability::Pressure, 1, 1);
        QTabletEvent ev(type, &pen, at, target.mapToGlobal(at), up ? 0 : 0.6, 0, 0, 0, 0, 0, Qt::NoModifier,
                        Qt::LeftButton, up ? Qt::NoButton : Qt::LeftButton);
        QApplication::sendEvent(&target, &ev);
    }
    void Drag(QPoint from, QPoint to) {
        Mouse(canvas, QEvent::MouseButtonPress, from);
        Mouse(canvas, QEvent::MouseMove, (from + to) / 2);
        Mouse(canvas, QEvent::MouseMove, to);
        Mouse(canvas, QEvent::MouseButtonRelease, to);
        QApplication::processEvents();
    }
    // Da régua até `to` (px de tela do canvas).
    void Pull(Qt::Orientation side, QPoint to, bool with_pen = false) {
        QWidget& strip = *rulers.Strip(side);
        const QPointF from(strip.width() / 2.0, strip.height() / 2.0);
        const QPointF end = to + (canvas.pos() - strip.pos());
        if (with_pen) {
            Pen(strip, QEvent::TabletPress, from);
            Pen(strip, QEvent::TabletMove, end);
            Pen(strip, QEvent::TabletRelease, end);
        } else {
            Mouse(strip, QEvent::MouseButtonPress, from);
            Mouse(strip, QEvent::MouseMove, end);
            Mouse(strip, QEvent::MouseButtonRelease, end);
        }
        QApplication::processEvents();
    }
    // Retângulo de tinta na camada ativa.
    void Paint(const RectI& r) {
        Layer& layer = *canvas.GetCanvas()->ActiveLayer();
        for (int y = r.y0; y < r.y1; ++y) {
            for (int x = r.x0; x < r.x1; ++x) {
                layer.Grid().SetPixel(x, y, kInk);
            }
        }
        canvas.RecompositeAll();
    }
    [[nodiscard]] RectI Content() const { return canvas.GetCanvas()->ActiveLayer()->Grid().ContentBounds(); }
};

// Com DRAW_TEST_SHOTS=<pasta>, guarda a imagem da tela para olhar.
void Shot(QWidget& widget, const char* name) {
    if (const QByteArray folder = qgetenv("DRAW_TEST_SHOTS"); !folder.isEmpty()) {
        widget.grab().save(QString::fromLocal8Bit(folder) + "/" + name + ".png");
    }
}

bool Is(const RectI& r, int x0, int y0, int x1, int y1) {
    return r.x0 == x0 && r.y0 == y0 && r.x1 == x1 && r.y1 == y1;
}

void TestPullAndDrag() {
    std::cout << "[1] puxar da régua, arrastar, apagar, travar, esconder" << std::endl;
    Window w;
    w.canvas.SetZoom(0.25F);   // a folha inteira na tela
    QWidget& top = *w.rulers.Strip(Qt::Horizontal);
    QWidget& left = *w.rulers.Strip(Qt::Vertical);
    assert(top.isVisible() && left.isVisible());
    // As faixas não cobrem o canvas.
    assert(!top.geometry().intersects(w.canvas.geometry()) && !left.geometry().intersects(w.canvas.geometry()));

    // Riscando, a régua só repinta o marcador do ponteiro: nunca a faixa toda.
    struct PaintSpy : QObject {
        int widest = 0;
        bool eventFilter(QObject*, QEvent* event) override {
            if (event->type() == QEvent::Paint) {
                for (const QRect& part : static_cast<QPaintEvent*>(event)->region()) {
                    widest = std::max(widest, std::max(part.width(), part.height()));
                }
            }
            return false;
        }
    } spy;
    QApplication::processEvents();
    top.installEventFilter(&spy);
    left.installEventFilter(&spy);
    Window::Mouse(w.canvas, QEvent::MouseButtonPress, w.Screen(300, 300));
    for (int i = 1; i <= 20; ++i) {
        Window::Mouse(w.canvas, QEvent::MouseMove, w.Screen(300 + 40 * i, 300 + 20 * i));
        QApplication::processEvents();
    }
    Window::Mouse(w.canvas, QEvent::MouseButtonRelease, w.Screen(1100, 700));
    QApplication::processEvents();
    assert(spy.widest > 0 && spy.widest <= kRulerThicknessPx);
    top.removeEventFilter(&spy);
    left.removeEventFilter(&spy);
    w.canvas.Undo();
    w.canvas.GetCanvas()->SetModified(false);

    const uint64_t pixels = TestHash::HashCanvasPixels(*w.canvas.GetCanvas());
    const size_t steps = w.canvas.History().UndoSteps();
    const QPoint a = w.Screen(300, 200);
    w.Pull(Qt::Horizontal, a);
    w.Pull(Qt::Vertical, a, /*with_pen=*/true);
    const double zoom = w.canvas.ViewportZoom();
    assert(w.Guides().horizontal.size() == 1 && std::abs(w.Guides().horizontal[0] - 200) <= 1 / zoom);
    assert(w.Guides().vertical.size() == 1 && std::abs(w.Guides().vertical[0] - 300) <= 1 / zoom);
    w.Pull(Qt::Horizontal, QPoint(40, -4));   // solta ainda na régua: nada nasce
    assert(w.Guides().horizontal.size() == 1);

    // Com a caneta na mão a guia não atrapalha: só Mover e Régua a pegam.
    w.panel.SelectTool(ToolId::Move);
    const double x = w.Guides().vertical[0];
    w.Drag(w.Screen(x, 260), w.Screen(420, 260));
    assert(std::abs(w.Guides().vertical[0] - 420) <= 1 / zoom && w.Guides().vertical.size() == 1);
    // Esc no meio devolve a guia ao lugar.
    const double kept = w.Guides().vertical[0];
    Window::Mouse(w.canvas, QEvent::MouseButtonPress, w.Screen(kept, 260));
    Window::Mouse(w.canvas, QEvent::MouseMove, w.Screen(100, 260));
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&w.canvas, &esc);
    Window::Mouse(w.canvas, QEvent::MouseButtonRelease, w.Screen(100, 260));
    assert(w.Guides().vertical[0] == kept);

    w.Action("actionTravarGuias")->trigger();
    w.Drag(w.Screen(kept, 260), w.Screen(100, 260));
    assert(w.Guides().vertical[0] == kept);
    w.Action("actionTravarGuias")->trigger();
    w.panel.SelectTool(ToolId::Ruler);
    w.Drag(w.Screen(kept, 260), QPoint(-6, 300));   // de volta à régua
    assert(w.Guides().vertical.empty() && w.Guides().horizontal.size() == 1);

    // Puxar com as guias escondidas mostra de novo, e o menu acompanha.
    w.Action("actionMostrarGuias")->trigger();
    assert(!Handler::State(w.canvas).visible);
    w.Pull(Qt::Vertical, a);
    assert(Handler::State(w.canvas).visible && w.Action("actionMostrarGuias")->isChecked());

    w.Action("actionGuiaVertical")->trigger();
    w.Action("actionGuiaVertical")->trigger();   // a mesma não se repete
    assert(w.Guides().vertical.size() == 2 && w.Guides().vertical.back() == w.canvas.GetCanvas()->Width() / 2);
    w.Action("actionLimparGuias")->trigger();
    assert(w.Guides().Empty() && !w.Action("actionLimparGuias")->isEnabled());

    assert(TestHash::HashCanvasPixels(*w.canvas.GetCanvas()) == pixels);
    assert(w.canvas.History().UndoSteps() == steps && !w.canvas.GetCanvas()->IsModified());
}

void TestMiddleAndRuler() {
    std::cout << "[2] travar no meio da folha e transformar a guia em régua" << std::endl;
    Window w;
    w.canvas.SetZoom(0.5F);
    QApplication::processEvents();
    const int middle = w.canvas.GetCanvas()->Width() / 2;
    const QPoint near = w.Screen(middle + 12, 300);   // 6 px de tela depois do meio
    // Puxando devagar para ver o aviso no meio do gesto.
    const auto hold = [&w](QPoint at) {
        Handler::BeginPull(w.canvas, SheetAxis::Vertical);
        Handler::DragTo(w.canvas, at);
    };
    hold(near);
    assert(Handler::State(w.canvas).drag->centered && Handler::State(w.canvas).drag->at == middle);
    Shot(w.main, "guia_meio");
    Handler::DragTo(w.canvas, w.Screen(middle + 40, 300));   // passou da folga: solta
    assert(!Handler::State(w.canvas).drag->centered);
    Shot(w.main, "guia_fora_do_meio");
    Handler::CancelDrag(w.canvas);
    w.Action("actionEncaixarGuias")->trigger();   // encaixe desligado: não trava
    hold(near);
    assert(!Handler::State(w.canvas).drag->centered);
    Handler::CancelDrag(w.canvas);
    w.Action("actionEncaixarGuias")->trigger();
    w.Pull(Qt::Vertical, near);
    assert(w.Guides().vertical.size() == 1 && w.Guides().vertical[0] == middle);

    const auto menu_at = [&w](QPoint at) {
        emit w.canvas.canvasContextMenuRequested(w.canvas.mapToGlobal(at));
        auto* menu = w.canvas.findChild<QMenu*>("menuGuia");
        QWidget* const popup = QApplication::activePopupWidget();
        assert(popup && (!menu || popup == menu));
        return menu;
    };
    const auto close_popup = []() {
        QApplication::activePopupWidget()->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    };
    // Com o pincel na mão, ou longe da guia, o menu é o de sempre.
    assert(!menu_at(w.Screen(middle, 300)));
    close_popup();
    w.panel.SelectTool(ToolId::Move);
    assert(!menu_at(w.Screen(middle + 60, 300)));
    close_popup();

    const size_t steps = w.canvas.History().UndoSteps();
    QMenu* menu = menu_at(w.Screen(middle, 300));
    assert(menu && menu->actions().size() == 2);
    menu->actions()[0]->trigger();
    close_popup();
    const StrokeGuide& ruler = CanvasGuideHandler::Guide(w.canvas);
    assert(w.Guides().vertical.empty() && ruler.Selected() && ruler.kind == GuideKind::RulerOnLine);
    assert(ruler.Selected()->a.x == middle && ruler.Selected()->b.x == middle && ruler.Selected()->a.y < ruler.Selected()->b.y);
    assert(w.canvas.History().UndoSteps() == steps);
    // O traço corre em cima dela, mesmo com a mão torta.
    w.panel.SelectTool(ToolId::Pen);
    w.Drag(w.Screen(middle + 50, 300), w.Screen(middle - 40, 500));
    const RectI stroke = w.Content();
    assert(!stroke.IsEmpty() && std::abs((stroke.x0 + stroke.x1) / 2 - middle) <= 1 && stroke.x1 - stroke.x0 <= 14);

    w.Action("actionGuiaHorizontal")->trigger();
    w.panel.SelectTool(ToolId::Ruler);
    menu = menu_at(w.Screen(300, w.canvas.GetCanvas()->Height() / 2.0));
    assert(menu);
    menu->actions()[1]->trigger();
    close_popup();
    assert(w.Guides().Empty() && ruler.Selected()->a.x == middle);
    CanvasGuideHandler::SetKind(w.canvas, GuideKind::Off);
}

void TestTurnedView() {
    std::cout << "[3] graduação e guia certas com a vista girada e espelhada" << std::endl;
    Window w;
    for (const float degrees : {0.0F, 90.0F, 180.0F, 270.0F}) {
        for (const bool flipped : {false, true}) {
            w.canvas.SetRotationDegrees(degrees);
            if (w.canvas.IsHorizontalFlipped() != flipped) {
                w.canvas.ToggleFlip();
            }
            Handler::ClearLines(w.canvas);
            const QPoint at(w.canvas.width() / 2 + 60, w.canvas.height() / 2 + 45);
            const Vec2 under = w.canvas.MapScreenToCanvas(at);
            const RulerScale top = RulerScaleOf(w.canvas, Qt::Horizontal);
            assert(top.shows_x == (degrees == 0.0F || degrees == 180.0F));
            // O número da régua embaixo do ponteiro é o do canvas.
            assert(std::abs(top.start + top.per_px * at.x() - (top.shows_x ? under.x : under.y)) < 1e-6);
            const RulerScale left = RulerScaleOf(w.canvas, Qt::Vertical);
            assert(left.shows_x != top.shows_x);
            w.Pull(Qt::Horizontal, at);
            // Puxada de cima, corre deitada na tela: passa pelo ponteiro em toda a largura.
            const auto& lines = w.Guides().Lines(top.shows_x ? SheetAxis::Horizontal : SheetAxis::Vertical);
            assert(lines.size() == 1 && std::abs(lines[0] - (top.shows_x ? under.y : under.x)) <= 0.5);
        }
    }
    // Inclinada: os números seguem certos na borda.
    w.canvas.SetRotationDegrees(20);
    const RulerScale tilted = RulerScaleOf(w.canvas, Qt::Horizontal);
    const Vec2 edge = w.canvas.MapScreenToCanvas(QPointF(250, 0));
    assert(std::abs(tilted.start + 250 * tilted.per_px - (tilted.shows_x ? edge.x : edge.y)) < 1e-6);
    w.rulers.Strip(Qt::Horizontal)->grab();
    assert(RulerLabelStep(1) == 100 && RulerLabelStep(0.01) == 1 && RulerLabelStep(3) == 200);
}

void TestSnapping() {
    std::cout << "[4] encaixe em cada ferramenta, e desligado" << std::endl;
    Window w;
    w.canvas.SetZoom(1);
    QApplication::processEvents();
    const int cx = w.canvas.GetCanvas()->Width() / 2;
    const int cy = w.canvas.GetCanvas()->Height() / 2;
    const auto guide = [&w, cx, cy](SheetAxis axis, double at) {
        // Pela porta de sempre: puxar e largar.
        Handler::BeginPull(w.canvas, axis);
        const Vec2 view = w.canvas.CanvasToScreen(axis == SheetAxis::Vertical ? Vec2(at, cy) : Vec2(cx, at),
                                                  Vec2(w.canvas.width() * 0.5, w.canvas.height() * 0.5));
        Handler::DragTo(w.canvas, QPointF(view.x, view.y));
        Handler::EndDrag(w.canvas);
    };
    const int gx = cx - 100;
    const int gy = cy - 80;
    guide(SheetAxis::Vertical, gx);
    guide(SheetAxis::Horizontal, gy);
    assert(w.Guides().vertical[0] == gx && w.Guides().horizontal[0] == gy);

    w.panel.SelectTool(ToolId::SelectRect);
    w.Drag(w.Screen(gx + 5, gy - 6), w.Screen(cx + 50, cy + 40));
    RectI box = w.canvas.GetCanvas()->GetSelection().Bounds();
    assert(box.x0 == gx && box.y0 == gy && std::abs(box.x1 - (cx + 50)) <= 1);
    w.canvas.Deselect();
    w.Action("actionEncaixarGuias")->trigger();
    w.Drag(w.Screen(gx + 5, gy - 6), w.Screen(cx + 50, cy + 40));
    box = w.canvas.GetCanvas()->GetSelection().Bounds();
    assert(std::abs(box.x0 - (gx + 5)) <= 1 && std::abs(box.y0 - (gy - 6)) <= 1);
    w.canvas.Deselect();
    w.Action("actionEncaixarGuias")->trigger();

    // Mover: a borda esquerda e o topo do desenho encostam; o ponteiro solta 4 px antes.
    w.Paint(RectI(cx, cy, cx + 60, cy + 40));
    w.panel.SelectTool(ToolId::Move);
    w.Drag(w.Screen(cx + 20, cy + 20), w.Screen(gx + 24, gy + 17));
    assert(Is(w.Content(), gx, gy, gx + 60, gy + 40));
    w.canvas.Undo();
    // O centro também encaixa: o ponteiro leva o meio a 3 px da guia.
    w.Drag(w.Screen(cx + 20, cy + 20), w.Screen(gx - 30 + 23, cy + 60));
    assert(w.Content().x0 == gx - 30);
    w.canvas.Undo();

    // Ctrl+T: mover o quadro e puxar o canto.
    w.panel.SelectTool(ToolId::Move);
    w.canvas.StartTransform();
    w.Drag(w.Screen(cx + 30, cy + 20), w.Screen(gx + 34, gy + 25));
    QRectF frame = w.canvas.TransformBoundingBox();
    assert(std::abs(frame.left() - gx) < 1e-6 && std::abs(frame.top() - gy) < 1e-6);
    w.canvas.CancelTransform();
    w.canvas.StartTransform();
    w.Drag(w.Screen(cx, cy), w.Screen(gx + 6, gy - 5));
    frame = w.canvas.TransformBoundingBox();
    assert(std::abs(frame.left() - gx) < 1e-6 && std::abs(frame.top() - gy) < 1e-6);
    assert(std::abs(frame.right() - (cx + 60)) < 1e-6);
    w.canvas.CancelTransform();

    // Formas: o contorno do retângulo cheio começa na guia.
    w.canvas.GetCanvas()->ActiveLayer()->Grid().Clear();
    w.panel.SelectTool(ToolId::Shape);
    const auto& options = w.panel.ShapeOptions();
    options.kind->setCurrentIndex(options.kind->findData(static_cast<int>(ShapeKind::Rectangle)));
    options.paint->setCurrentIndex(options.paint->findData(static_cast<int>(ShapePaint::Fill)));
    w.Drag(w.Screen(gx + 6, gy + 6), w.Screen(cx, cy));
    assert(w.Content().x0 == gx && w.Content().y0 == gy);
    w.canvas.Undo();

    // Recorte: a folha corta em cima da guia, e as guias andam com o desenho (também no desfazer).
    w.panel.SelectTool(ToolId::Crop);
    w.Drag(w.Screen(gx + 5, gy + 5), w.Screen(cx + 80, cy + 80));
    w.canvas.ExecuteCrop();
    assert(w.canvas.GetCanvas()->Width() < 2 * cx);
    assert(w.Guides().vertical[0] == 0 && w.Guides().horizontal[0] == 0);
    w.canvas.Undo();
    assert(w.canvas.GetCanvas()->Width() == 2 * cx && w.Guides().vertical[0] == gx && w.Guides().horizontal[0] == gy);
    w.canvas.Redo();
    assert(w.Guides().vertical[0] == 0);
    w.canvas.Undo();

    // Pincel não encaixa: o traço passa por onde a mão passou.
    w.panel.SelectTool(ToolId::Pen);
    w.Drag(w.Screen(gx + 6, cy), w.Screen(gx + 6, cy + 60));
    const RectI stroke = w.Content();
    assert(!stroke.IsEmpty() && std::abs((stroke.x0 + stroke.x1) / 2 - (gx + 6)) <= 2);
}

void TestDocumentsAndFloating() {
    std::cout << "[5] guias por documento e réguas no canvas destacado" << std::endl;
    Window w;
    w.Action("actionGuiaVertical")->trigger();
    QTimer::singleShot(0, [&w]() {
        auto* dialog = qobject_cast<NewCanvasDialog*>(QApplication::activeModalWidget());
        assert(dialog);
        // O modelo de mangá vem junto com o tamanho.
        auto* presets = dialog->findChild<QComboBox*>("comboPresets");
        presets->setCurrentIndex(presets->findText(QStringLiteral("Mangá B5"), Qt::MatchStartsWith));
        assert(dialog->Margins() == MarginModels::Margins(MarginModels::BuiltIn::MangaB5));
        Shot(*dialog, "novo_canvas");
        dialog->accept();
    });
    w.Action("actionNovo")->trigger();
    QApplication::processEvents();
    assert(w.Guides().vertical.empty() && !w.Guides().margins.Empty());
    const MarginLines lines = MarginLinesOf(w.Guides().margins, 2220, 3106, 300);
    assert(std::abs(lines.cut->x1 - lines.cut->x0 - 182 / 25.4 * 300) <= 1.5);    // corte B5
    assert(std::abs(lines.safe->y1 - lines.safe->y0 - 220 / 25.4 * 300) <= 1.5);  // quadro interno
    w.canvas.SetZoom(0.2F);
    w.Pull(Qt::Horizontal, QPoint(w.canvas.width() / 2, 200));
    w.Pull(Qt::Vertical, QPoint(w.canvas.width() / 2, 200));
    Shot(w.main, "reguas");
    w.canvas.SetRotationDegrees(25);
    Shot(w.main, "reguas_giradas");
    w.canvas.SetRotationDegrees(0);
    auto* tabs = w.main.findChild<QTabBar*>("DocTabBar");
    assert(tabs);
    tabs->setCurrentIndex(0);
    QApplication::processEvents();
    assert(w.Guides().vertical.size() == 1 && w.Guides().margins.Empty());

    QWidget* const docked = w.canvas.parentWidget();
    assert(w.main.FloatCanvas());
    QApplication::processEvents();
    assert(w.canvas.parentWidget() != docked && docked->layout()->contentsMargins().top() == 0);
    QWidget& top = *w.rulers.Strip(Qt::Horizontal);
    assert(top.parentWidget() == w.canvas.parentWidget() && top.isVisible());
    assert(!top.geometry().intersects(w.canvas.geometry()));
    w.Pull(Qt::Horizontal, QPoint(w.canvas.width() / 2, w.canvas.height() / 2));
    assert(w.Guides().horizontal.size() == 1);
    w.main.DockCanvas();
    QApplication::processEvents();
    assert(top.parentWidget() == docked && docked->layout()->contentsMargins().top() == kRulerThicknessPx);

    // Réguas desligadas: o canvas ocupa tudo de novo, e a escolha fica guardada.
    assert(w.main.SettingsStore().Settings().sheet_guides.rulers);
    w.Action("actionMostrarReguas")->trigger();
    QApplication::processEvents();
    assert(!top.isVisible() && docked->layout()->contentsMargins().top() == 0);
    assert(!w.main.SettingsStore().Settings().sheet_guides.rulers);
}

void TestMarginsDialog() {
    std::cout << "[6] diálogo de margens: prévia, unidade, quatro lados, modelos, cancelar" << std::endl;
    Window w;
    const auto with_dialog = [&w](auto use) {
        QTimer::singleShot(0, [&use]() {
            auto* dialog = qobject_cast<SheetMarginsDialog*>(QApplication::activeModalWidget());
            assert(dialog);
            use(*dialog);
        });
        w.Action("actionMargensFolha")->trigger();
    };
    const auto spin = [](SheetMarginsDialog& d, const char* name) { return d.findChild<QDoubleSpinBox*>(name); };
    const auto model = [](SheetMarginsDialog& d) { return d.findChild<QComboBox*>("comboModel"); };

    with_dialog([&](SheetMarginsDialog& d) {
        assert(d.findChild<QCheckBox*>("checkSame")->isChecked());
        spin(d, "spinLeft")->setValue(10);
        assert(spin(d, "spinTop")->value() == 10 && w.Guides().margins.top == 10);   // já na folha
        d.findChild<QCheckBox*>("checkSame")->setChecked(false);
        spin(d, "spinTop")->setValue(20);
        assert(spin(d, "spinLeft")->value() == 10 && !d.findChild<QPushButton*>("btnDeleteModel")->isEnabled());
        d.findChild<QComboBox*>("comboUnit")->setCurrentIndex(static_cast<int>(MarginUnit::Centimeters));
        assert(spin(d, "spinTop")->value() == 2 && spin(d, "spinLeft")->value() == 1);
        d.SaveModel(QStringLiteral("  Minha folha "));
        assert(model(d)->currentText() == QStringLiteral("Minha folha"));
        assert(d.findChild<QPushButton*>("btnDeleteModel")->isEnabled());
        Shot(d, "margens");
        d.accept();
    });
    const SheetMargins mine = w.Guides().margins;
    assert(mine.unit == MarginUnit::Centimeters && mine.top == 2);
    assert(w.main.SettingsStore().Settings().sheet_guides.templates.size() == 1);

    with_dialog([&](SheetMarginsDialog& d) {
        model(d)->setCurrentIndex(1);   // A4
        assert(w.Guides().margins == MarginModels::Margins(MarginModels::BuiltIn::A4));
        d.reject();
    });
    assert(w.Guides().margins == mine);   // cancelar devolve

    // O modelo salvo aparece no Novo Canvas; "Restaurar padrões" não o apaga; excluir, sim.
    NewCanvasDialog fresh;
    fresh.SetMarginTemplates(w.main.SettingsStore().Settings().sheet_guides.templates);
    auto* margins = fresh.findChild<QComboBox*>("comboMargins");
    margins->setCurrentIndex(margins->count() - 1);
    assert(margins->currentText() == QStringLiteral("Minha folha") && fresh.Margins() == mine);
    w.main.SettingsStore().ResetToDefaults();
    assert(w.main.SettingsStore().Settings().sheet_guides.templates.size() == 1);
    with_dialog([&](SheetMarginsDialog& d) {
        d.findChild<QPushButton*>("btnDeleteModel")->click();
        d.accept();
    });
    assert(w.main.SettingsStore().Settings().sheet_guides.templates.empty() && w.Guides().margins == mine);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    TestPullAndDrag();
    TestMiddleAndRuler();
    TestTurnedView();
    TestSnapping();
    TestDocumentsAndFloating();
    TestMarginsDialog();
    std::cout << "[PASS] SheetGuidesUi: 6 verificações." << std::endl;
    return 0;
}
