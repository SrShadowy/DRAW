// Cores recentes na janela real. Quais cores entram: a escolhida na roda, nos sliders, no
// hexadecimal e pelo teclado, e não só a do conta-gotas; arrastar anota só a cor final; acertar a
// cor aos poucos deixa só a última, até pintar com ela ou parar nela; transparente não entra; e cor
// que já está na lista não muda de lugar. E o lugar delas: aba do painel de cor que se destaca num
// painel próprio (botão, menu), volta ao fechar, ocupa a largura que tem, e sobrevive ao TAB, a
// reabrir o programa e ao "Arrumar painéis".
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_palette_widget.hpp"
#include "../src/ui/color/color_sliders_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/color/recent_color_tracker.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/workspace/workspace_layout_store.hpp"
#include "event_wait.hpp"
#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QSlider>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <cassert>
#include <iostream>
#include <set>
#include <vector>

using namespace Draw;

namespace {

constexpr int kPauseWaitMs = kRecentColorPauseMs * 2;
constexpr int kKeptWaitMs = kRecentColorKeptMs + 200;
constexpr int kSaveSettleMs = Draw::kLayoutSaveDebounceMs * 3;

struct Window {
    StartMain main;
    ColorWheelWidget& wheel;
    ColorSlidersWidget& sliders;

    Window() : wheel(*main.findChild<ColorWheelWidget*>("colorWheel")),
               sliders(*main.findChild<ColorSlidersWidget*>("colorSliders")) {
        main.resize(1280, 860);
        main.show();
        QApplication::processEvents();
    }
    [[nodiscard]] const std::vector<Color32>& Recent() { return main.SettingsStore().Settings().palette.recent_colors; }
    void Forget() {
        while (!Recent().empty()) {
            main.SettingsStore().RemoveRecentColor(Recent().front());
        }
    }
    [[nodiscard]] QDockWidget& Dock() { return *main.findChild<QDockWidget*>("DockRecentColors"); }
    [[nodiscard]] QTabWidget& Tabs() { return *main.findChild<QTabWidget*>("colorTabs"); }
    [[nodiscard]] ColorPaletteWidget& Palette() { return *main.findChild<ColorPaletteWidget*>(); }
    [[nodiscard]] bool InTab() { return Tabs().indexOf(&Palette()) >= 0; }
    [[nodiscard]] bool InDock() { return Dock().isAncestorOf(&Palette()) && !Dock().isHidden(); }

    // Arrasta no quadrado da roda, em frações dele.
    void DragWheel(QPointF from, QPointF to) {
        const QRectF sv = wheel.ShapeLayout().sv_rect;
        const auto at = [&sv](QPointF f) { return QPointF(sv.left() + sv.width() * f.x(), sv.top() + sv.height() * f.y()); };
        Mouse(wheel, QEvent::MouseButtonPress, at(from), Qt::LeftButton);
        constexpr int kSteps = 8;
        for (int i = 1; i <= kSteps; ++i) {
            Mouse(wheel, QEvent::MouseMove, at(from + (to - from) * i / kSteps), Qt::LeftButton);
        }
        Mouse(wheel, QEvent::MouseButtonRelease, at(to), Qt::NoButton);
        QApplication::processEvents();
    }
    void Stroke(int index) {
        CanvasWidget& canvas = *main.GetCanvasWidget();
        const QPointF start(canvas.width() * 0.4, canvas.height() * 0.3 + index * 20);
        Mouse(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton);
        Mouse(canvas, QEvent::MouseMove, start + QPointF(40, 5), Qt::LeftButton);
        Mouse(canvas, QEvent::MouseButtonRelease, start + QPointF(40, 5), Qt::NoButton);
        QApplication::processEvents();
    }
    static void Mouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(&target, &ev);
    }
};

// O tempo inteiro, com o laço de eventos rodando (PumpEventsFor volta no primeiro evento).
void RunFor(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        DrawTest::PumpEventsFor(5);
    }
}

void Pause() { RunFor(kPauseWaitMs); }

void TestWhatGetsRecorded() {
    std::cout << "[1] roda, sliders, hexadecimal e teclado entram; acertar a cor não enche a lista..." << std::endl;
    Window w;
    w.main.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    w.Forget();

    w.DragWheel({0.9, 0.1}, {0.6, 0.3});
    assert(w.Recent().empty());   // ainda no meio da escolha
    Pause();
    assert(w.Recent().size() == 1 && w.Recent()[0] == w.wheel.CurrentColor());   // só a cor final
    w.DragWheel({0.6, 0.3}, {0.5, 0.5});   // continua acertando: substitui
    Pause();
    assert(w.Recent().size() == 1 && w.Recent()[0] == w.wheel.CurrentColor());

    const Color32 painted = w.wheel.CurrentColor();
    w.Stroke(0);   // pintou: esta fica
    QSlider* red = w.sliders.findChildren<QSlider*>().front();
    red->setValue(red->value() > 128 ? 10 : 240);
    Pause();
    assert(w.Recent().size() == 2 && w.Recent()[0] == w.sliders.CurrentColor() && w.Recent()[1] == painted);

    auto* hex = w.wheel.findChild<QLineEdit*>();
    hex->setText("#12AB34");
    emit hex->textEdited(hex->text());
    emit hex->editingFinished();
    Pause();
    assert(w.Recent().size() == 2 && w.Recent()[0] == Color32(0x12, 0xAB, 0x34, 255));   // a dos sliders era tentativa

    w.Stroke(1);
    w.wheel.StepColor(40, 0, 0);   // atalho de matiz
    const Color32 stepped = w.wheel.CurrentColor();
    w.Stroke(2);   // pintou antes da pausa
    assert(w.Recent().size() == 3 && w.Recent()[0] == stepped);

    // Parou numa cor sem pintar: ela também fica.
    w.DragWheel({0.2, 0.2}, {0.3, 0.2});
    Pause();
    const Color32 kept = w.wheel.CurrentColor();
    RunFor(kKeptWaitMs);
    w.DragWheel({0.8, 0.8}, {0.7, 0.6});
    Pause();
    assert(w.Recent().size() == 5 && w.Recent()[1] == kept);
    w.Stroke(3);

    // Transparente não é cor; trocar entre cores que já estão lá não embaralha a lista.
    const std::vector<Color32> before = w.Recent();
    w.wheel.ToggleTransparent();
    Pause();
    w.Stroke(4);
    w.wheel.ToggleTransparent();
    Pause();
    assert(w.Recent() == before);
    hex->setText("#12AB34");
    emit hex->textEdited(hex->text());
    emit hex->editingFinished();
    Pause();
    assert(w.Recent() == before);
}

void TestPanelThatMoves() {
    std::cout << "[2] aba que vira painel: botão, largura, fechar, menu, TAB e arranjo de fábrica..." << std::endl;
    Window w;
    for (int i = 0; i < 12; ++i) {
        w.main.SettingsStore().AddRecentColor(Color32(static_cast<uint8_t>(i * 20), 90, 40, 255));
    }
    assert(w.InTab() && w.Dock().isHidden() && w.Tabs().count() == 3);

    if (qEnvironmentVariableIsSet("DRAW_RECENT_COLORS_SNAPSHOT")) {   // conferência visual, à mão
        w.Tabs().setCurrentWidget(&w.Palette());
        RunFor(30);
        w.Tabs().grab().save(qEnvironmentVariable("DRAW_RECENT_COLORS_SNAPSHOT") + ".aba.png");
    }
    w.Tabs().findChild<QToolButton*>("RecentColorsDetachButton")->click();
    RunFor(30);
    assert(w.InDock() && w.Palette().isVisible() && w.Tabs().count() == 2);
    assert(w.wheel.isVisible());   // a roda e as recentes à vista juntas
    assert(w.main.dockWidgetArea(&w.Dock()) == Qt::RightDockWidgetArea);
    // Encaixado logo abaixo do painel de cor.
    assert(w.Dock().geometry().top() > w.main.findChild<QDockWidget*>("DockColor")->geometry().top());
    assert(w.Dock().geometry().top() < w.main.findChild<QDockWidget*>("DockLayer")->geometry().top());
    // Com altura para ver as amostras, não só o título.
    int visible_swatches = 0;
    for (const QToolButton* swatch : w.Palette().findChildren<QToolButton*>()) {
        visible_swatches += swatch->visibleRegion().isEmpty() ? 0 : 1;
    }
    assert(visible_swatches >= 12);
    if (qEnvironmentVariableIsSet("DRAW_RECENT_COLORS_SNAPSHOT")) {
        w.main.grab().save(qEnvironmentVariable("DRAW_RECENT_COLORS_SNAPSHOT"));
    }

    // Solto e largo: as amostras cabem numa linha só; estreito, quebram. Nenhuma fica cortada.
    const auto rows = [&w]() {
        std::set<int> tops;
        for (const QToolButton* swatch : w.Palette().findChildren<QToolButton*>()) {
            if (swatch->isVisible()) {
                tops.insert(swatch->y());
                assert(swatch->geometry().right() < swatch->parentWidget()->width());
            }
        }
        return tops.size();
    };
    w.Dock().setFloating(true);
    w.Dock().resize(420, 240);
    RunFor(30);
    assert(rows() == 1);
    w.Dock().resize(120, 240);
    RunFor(30);
    assert(rows() >= 3);

    // Clicar numa amostra no painel solto escolhe a cor.
    QToolButton* swatch = nullptr;
    for (QToolButton* button : w.Palette().findChildren<QToolButton*>()) {
        if (button->isVisible() && button->toolTip() == "R40 G90 B40") {
            swatch = button;
        }
    }
    swatch->click();
    QApplication::processEvents();
    assert(w.wheel.CurrentColor() == Color32(40, 90, 40, 255) && w.main.GetBrushEngine().ActiveColor() == Color32(40, 90, 40, 255));

    w.Dock().close();   // o × devolve a aba
    QApplication::processEvents();
    assert(w.InTab() && w.Tabs().tabText(w.Tabs().count() - 1) == "Recentes");
    auto* menu = w.main.findChild<QMenu*>("menuPaineis");
    assert(menu->actions().contains(w.Dock().toggleViewAction()));
    w.Dock().toggleViewAction()->trigger();
    QApplication::processEvents();
    assert(w.InDock());

    for (int i = 0; i < 2; ++i) {   // TAB esconde e devolve
        const bool toggled = QMetaObject::invokeMethod(&w.main, "ToggleImmersiveMode", Qt::DirectConnection);
        assert(toggled);
        QApplication::processEvents();
    }
    assert(w.InDock() && w.Palette().isVisible());
    w.main.findChild<QAction*>("actionArrumarPaineis")->trigger();
    QApplication::processEvents();
    assert(w.InTab() && w.Dock().isHidden());
}

void TestReopen() {
    std::cout << "[3] reabrir o programa: painel aberto continua painel, com as cores..." << std::endl;
    std::vector<Color32> colors;
    {
        Window w;
        if (w.Dock().isHidden()) {
            w.Dock().toggleViewAction()->trigger();
        }
        QApplication::processEvents();
        assert(w.InDock());
        colors = w.Recent();
        assert(!colors.empty());
        RunFor(kSaveSettleMs);
        w.main.close();
    }
    Window again;
    assert(again.InDock() && again.Palette().isVisible() && again.Tabs().count() == 2);
    assert(again.Recent() == colors);
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    qputenv("LOCALAPPDATA", temp_home.path().toUtf8());
    QApplication app(argc, argv);
    TestWhatGetsRecorded();
    TestPanelThatMoves();
    TestReopen();
    std::cout << "RecentColorsUi: OK" << std::endl;
    return 0;
}
