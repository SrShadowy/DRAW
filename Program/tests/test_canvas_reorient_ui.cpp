// F51 — menu Imagem → Girar/Espelhar: a ação gira a FOLHA (não a vista), num passo de desfazer, e a
// tela é recomposta com o desenho no lugar novo.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QAction>
#include <QApplication>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 860;
constexpr Color32 kRed(255, 0, 0, 255);

QAction* Action(StartMain& window, const char* object_name) {
    QAction* action = window.findChild<QAction*>(QString::fromLatin1(object_name));
    assert(action && "ação do menu Imagem não encontrada");
    return action;
}

void TestMenuRotatesTheSheet() {
    std::cout << "[1] Imagem → Girar 90° Horário gira a folha num passo de desfazer" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    auto canvas = window.ActiveCanvas();
    CanvasWidget* widget = window.GetCanvasWidget();
    assert(canvas && widget);
    const int32_t w = canvas->Width();
    const int32_t h = canvas->Height();
    assert(w != h);   // o documento de fábrica é retangular: o giro troca as dimensões
    Layer* layer = canvas->ActiveLayer();
    layer->Grid().SetPixel(3, 5, kRed);
    layer->BumpRevision();

    const size_t undo_before = widget->History().UndoSteps();
    Action(window, "actionGirarCanvasHorario")->trigger();
    QApplication::processEvents();
    assert(canvas->Width() == h && canvas->Height() == w);
    assert(layer->Grid().GetPixel(h - 1 - 5, 3) == kRed);
    assert(widget->History().UndoSteps() == undo_before + 1);

    widget->Undo();
    QApplication::processEvents();
    assert(canvas->Width() == w && canvas->Height() == h);
    assert(layer->Grid().GetPixel(3, 5) == kRed);

    Action(window, "actionEspelharCanvasHorizontal")->trigger();
    QApplication::processEvents();
    assert(layer->Grid().GetPixel(w - 1 - 3, 5) == kRed);
    assert(canvas->Width() == w && canvas->Height() == h);
    for (const char* name : {"actionGirarCanvasAntiHorario", "actionGirarCanvas180", "actionEspelharCanvasVertical"}) {
        assert(Action(window, name)->isEnabled());
    }
}

void TestRoomRotatesOnlyTheView() {
    std::cout << "[2] Na sala do coop: girar/espelhar vale só na vista local, a folha não muda" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    auto canvas = window.ActiveCanvas();
    CanvasWidget* widget = window.GetCanvasWidget();
    CanvasWidget::CoopEditHooks hooks;
    hooks.in_session = []() { return true; };
    widget->SetCoopEditHooks(hooks);
    const int32_t w = canvas->Width();
    const int32_t h = canvas->Height();
    canvas->ActiveLayer()->Grid().SetPixel(3, 5, kRed);
    const size_t undo_before = widget->History().UndoSteps();
    const double rotation_before = widget->ViewportRotation();
    const bool flipped_before = widget->IsHorizontalFlipped();

    Action(window, "actionGirarCanvasHorario")->trigger();
    QApplication::processEvents();
    assert(canvas->Width() == w && canvas->Height() == h);
    assert(canvas->ActiveLayer()->Grid().GetPixel(3, 5) == kRed);
    assert(widget->History().UndoSteps() == undo_before);
    assert(widget->ViewportRotation() != rotation_before);

    Action(window, "actionEspelharCanvasHorizontal")->trigger();
    QApplication::processEvents();
    assert(widget->IsHorizontalFlipped() != flipped_before);
    assert(canvas->ActiveLayer()->Grid().GetPixel(3, 5) == kRed);
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);
    TestMenuRotatesTheSheet();
    TestRoomRotatesOnlyTheView();
    std::cout << "CanvasReorientUi: todos os testes passaram." << std::endl;
    return 0;
}
