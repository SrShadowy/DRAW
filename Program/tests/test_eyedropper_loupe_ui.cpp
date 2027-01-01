// Lupa do conta-gotas na janela real: aparece ao passar com a ferramenta ou com a tecla temporária,
// mostra os pixels como estão na tela, compara a cor nova com a atual e some quando não vale.
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/color/eyedropper_loupe.hpp"
#include "../src/ui/dialogs/reference_window.h"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QStandardPaths>
#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

const Color32 kRed(220, 30, 30, 255);
const Color32 kBlue(20, 40, 220, 255);
const Color32 kStart(10, 120, 60, 255);
constexpr int kSplitX = 960;   // vermelho à esquerda, azul à direita
constexpr int kMiddle = EyedropperLoupe::kGridPixels / 2;

bool Same(const QColor& shown, Color32 expected) {
    return shown.red() == expected.r && shown.green() == expected.g && shown.blue() == expected.b;
}

struct Rig {
    StartMain window;
    CanvasWidget* canvas = nullptr;

    Rig() {
        window.resize(1200, 800);
        window.show();
        QApplication::processEvents();
        canvas = window.GetCanvasWidget();
        SparseGrid& grid = canvas->GetCanvas()->ActiveLayer()->Grid();
        for (int y = 440; y < 640; ++y) {
            for (int x = 860; x < 1060; ++x) {
                grid.SetPixel(x, y, x < kSplitX ? kRed : kBlue);
            }
        }
        canvas->RecompositeAll();
    }
    EyedropperLoupe* Loupe() { return window.findChild<EyedropperLoupe*>(QStringLiteral("eyedropperLoupe")); }
    bool Shown() { return Loupe() && Loupe()->isVisible(); }
    QPointF Screen(double x, double y) {
        const Vec2 s = canvas->CanvasToScreen(Vec2(x, y), Vec2(canvas->width() * 0.5, canvas->height() * 0.5));
        return QPointF(s.x, s.y);
    }
    void Mouse(QEvent::Type type, double x, double y, Qt::MouseButtons buttons) {
        const QPointF p = Screen(x, y);
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, p, canvas->mapToGlobal(p), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(canvas, &ev);
    }
    void Hover(double x, double y) { Mouse(QEvent::MouseMove, x, y, Qt::NoButton); }
    void Middle(QEvent::Type type, double x, double y) {   // botão do meio: move a vista
        const QPointF p = Screen(x, y);
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::MiddleButton;
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MiddleButton;
        QMouseEvent ev(type, p, canvas->mapToGlobal(p), button, held, Qt::NoModifier);
        QApplication::sendEvent(canvas, &ev);
    }
    void Key(QEvent::Type type, int key, Qt::KeyboardModifiers mods) {
        QKeyEvent ev(type, key, mods);
        QApplication::sendEvent(canvas, &ev);
    }
    void Leave() {
        QEvent ev(QEvent::Leave);
        QApplication::sendEvent(canvas, &ev);
    }
};

void TestHoverAndPick(Rig& r) {
    std::cout << "[1] passar com a ferramenta mostra os pixels e as duas cores" << std::endl;
    emit r.canvas->colorPicked(kStart);
    r.window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    r.Hover(910.5, 540.5);
    assert(!r.Shown());   // com o pincel, nada
    r.window.GetToolPanelWidget()->SelectTool(ToolId::Eyedropper);
    r.Hover(kSplitX - 0.5, 540.5);   // o último pixel vermelho
    assert(r.Shown());
    const EyedropperLoupe::Reading& shown = r.Loupe()->Shown();
    assert(shown.now == kRed && shown.current == kStart);
    assert(Same(shown.pixels.pixelColor(kMiddle, kMiddle), kRed));
    assert(Same(shown.pixels.pixelColor(kMiddle + 1, kMiddle), kBlue));
    if (qEnvironmentVariableIsSet("DRAW_LOUPE_SHOT")) {
        r.window.grab().save(qEnvironmentVariable("DRAW_LOUPE_SHOT"));
    }

    std::cout << "[2] arrastar compara com a cor de antes; so ao soltar a cor e escolhida" << std::endl;
    std::vector<Color32> picked;
    const auto link = QObject::connect(r.canvas, &CanvasWidget::colorPicked, r.canvas,
                                       [&picked](Color32 c) { picked.push_back(c); });
    r.Mouse(QEvent::MouseButtonPress, 910.5, 540.5, Qt::LeftButton);
    r.Mouse(QEvent::MouseMove, 1010.5, 540.5, Qt::LeftButton);
    assert(picked.empty() && r.Shown());
    assert(r.Loupe()->Shown().now == kBlue && r.Loupe()->Shown().current == kStart);
    r.Mouse(QEvent::MouseButtonRelease, 1010.5, 540.5, Qt::NoButton);
    assert(picked.size() == 1 && picked.front() == kBlue);
    assert(r.Shown() && r.Loupe()->Shown().current == kBlue);   // escolhida: o anel fica de uma cor só
    QObject::disconnect(link);
}

void TestFlippedAndHidden(Rig& r) {
    std::cout << "[3] vista espelhada: a lupa mostra como na tela" << std::endl;
    r.canvas->ToggleFlip();
    r.Hover(kSplitX - 0.5, 540.5);
    assert(Same(r.Loupe()->Shown().pixels.pixelColor(kMiddle - 1, kMiddle), kBlue));
    assert(Same(r.Loupe()->Shown().pixels.pixelColor(kMiddle + 1, kMiddle), kRed));
    r.canvas->ToggleFlip();

    std::cout << "[4] some fora da folha, fora do canvas, com a mao e ao trocar de ferramenta" << std::endl;
    r.Hover(-3, 540.5);
    assert(!r.Shown());
    r.Hover(910.5, 540.5);
    assert(r.Shown());
    r.Leave();
    assert(!r.Shown());
    r.Hover(910.5, 540.5);
    r.Key(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    assert(!r.Shown());
    r.Key(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
    assert(r.Shown());
    r.Middle(QEvent::MouseButtonPress, 910.5, 540.5);
    assert(!r.Shown());
    r.Middle(QEvent::MouseMove, 920.5, 540.5);
    assert(!r.Shown());
    r.Middle(QEvent::MouseButtonRelease, 910.5, 540.5);
    assert(r.Shown());
    r.window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    assert(!r.Shown());
}

void TestKeyAndSwitch(Rig& r) {
    std::cout << "[5] a tecla temporaria mostra sem mexer a caneta; Ctrl+Alt e do pincel" << std::endl;
    r.Hover(910.5, 540.5);
    r.Key(QEvent::KeyPress, Qt::Key_Alt, Qt::AltModifier);
    assert(r.Shown() && r.Loupe()->Shown().now == kRed);
    r.Key(QEvent::KeyPress, Qt::Key_Control, Qt::AltModifier | Qt::ControlModifier);
    assert(!r.Shown());
    r.Key(QEvent::KeyRelease, Qt::Key_Control, Qt::AltModifier);
    assert(r.Shown());
    r.Key(QEvent::KeyRelease, Qt::Key_Alt, Qt::NoModifier);
    assert(!r.Shown());

    std::cout << "[6] a opcao do menu da roda desliga esta lupa tambem" << std::endl;
    r.window.GetToolPanelWidget()->SelectTool(ToolId::Eyedropper);
    r.Hover(910.5, 540.5);
    assert(r.Shown());
    auto* wheel = r.window.findChild<ColorWheelWidget*>();
    wheel->SetLoupeEnabled(false);
    r.Hover(920.5, 540.5);
    assert(!r.Shown());
    wheel->SetLoupeEnabled(true);
}

void TestReferences(Rig& r) {
    std::cout << "[7] no quadro de referencias" << std::endl;
    r.window.GetToolPanelWidget()->SelectTool(ToolId::Eyedropper);
    emit r.canvas->colorPicked(kStart);
    r.window.ToggleReferenceWindow();
    reference_window* board = r.window.GetReferenceWindow();
    QImage image(40, 40, QImage::Format_ARGB32);
    image.fill(QColor(12, 200, 90));
    board->SetImage(image);
    QApplication::processEvents();
    auto* view = board->findChild<QWidget*>(QStringLiteral("imageView"));
    const auto move_to = [&](const QPointF& board_point) {
        const QPointF p = board->ViewPointOf(board_point);
        QMouseEvent ev(QEvent::MouseMove, p, view->mapToGlobal(p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view, &ev);
    };
    move_to(QPointF(19.5, 0.5));   // a última coluna da imagem
    // Presa no desenho, a janela divide com o canvas a mesma dona: esta lupa é a que está à vista.
    EyedropperLoupe* loupe = nullptr;
    for (auto* candidate : view->window()->findChildren<EyedropperLoupe*>(QStringLiteral("eyedropperLoupe"))) {
        loupe = candidate->isVisible() ? candidate : loupe;
    }
    assert(loupe);
    assert(loupe->Shown().now == Color32(12, 200, 90, 255) && loupe->Shown().current == kStart);
    assert(loupe->Shown().pixels.pixelColor(kMiddle + 1, kMiddle).alpha() == 0);   // já é fora dela
    const QPointF inside = board->ViewPointOf(QPointF());
    QMouseEvent pan(QEvent::MouseButtonPress, inside, view->mapToGlobal(inside), Qt::MiddleButton, Qt::MiddleButton,
                    Qt::NoModifier);
    QApplication::sendEvent(view, &pan);
    assert(!loupe->isVisible());
    QMouseEvent stop(QEvent::MouseButtonRelease, inside, view->mapToGlobal(inside), Qt::MiddleButton, Qt::NoButton,
                     Qt::NoModifier);
    QApplication::sendEvent(view, &stop);
    move_to(QPointF());
    assert(loupe->isVisible());
    move_to(QPointF(60, 0));
    assert(!loupe->isVisible());
    r.window.ToggleReferenceWindow();
}

// Medida, não teste: quanto custa mover a lupa com muitas camadas.
void ReportCost(Rig& r) {
    for (int i = 0; i < 100; ++i) {
        r.canvas->GetCanvas()->AddLayer("Cheia")->Grid().SetPixel(910, 540, kRed);
    }
    constexpr int kMoves = 100;
    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < kMoves; ++i) {
        r.Hover(880.5 + i % 60, 540.5);
    }
    std::cout << "    100 camadas: " << static_cast<double>(clock.nsecsElapsed()) / 1e6 / kMoves
              << " ms por movimento" << std::endl;
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    Rig rig;
    TestHoverAndPick(rig);
    TestFlippedAndHidden(rig);
    TestKeyAndSwitch(rig);
    TestReferences(rig);
    ReportCost(rig);
    std::cout << "[PASS] EyedropperLoupeUi" << std::endl;
    return 0;
}
