// F41b — um conta-gotas para o canvas e as referências: a ferramenta, a tecla temporária e o botão
// "Pegar cor" são a mesma coisa, e pegar cor na referência não toca o documento.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/dialogs/reference_window.h"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include <QPushButton>
#include <QStandardPaths>
#include <cassert>
#include <iostream>

using namespace Draw;

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    StartMain window;
    window.show();
    CanvasWidget* canvas = window.GetCanvasWidget();
    ToolPanelWidget* tools = window.GetToolPanelWidget();
    tools->SelectTool(ToolId::Eyedropper);
    window.ToggleReferenceWindow();
    QApplication::processEvents();
    reference_window* references = window.GetReferenceWindow();
    assert(references && references->IsPickMode());   // já abre com a ferramenta escolhida

    std::cout << "[1] trocar de ferramenta liga e desliga o modo da janela" << std::endl;
    tools->SelectTool(ToolId::Bucket);
    const ToolId before = canvas->ActiveToolId();   // a categoria pode lembrar outra ferramenta dela
    assert(before != ToolId::Eyedropper);
    assert(!references->IsPickMode());
    auto* button = references->findChild<QPushButton*>(QStringLiteral("btnPick"));
    assert(button && !button->isChecked());

    std::cout << "[2] o botao da janela escolhe a ferramenta e devolve a anterior" << std::endl;
    button->click();
    assert(canvas->ActiveToolId() == ToolId::Eyedropper && references->IsPickMode());
    button->click();
    assert(canvas->ActiveToolId() == before && !references->IsPickMode());

    std::cout << "[3] a tecla temporaria e a das Preferencias" << std::endl;
    InputSettings settings = canvas->GetInputSettings();
    settings.modifiers[static_cast<size_t>(ModifierFunction::TempEyedropper)] = ModifierKey::Ctrl;
    canvas->SetInputSettings(settings);
    QImage image(40, 40, QImage::Format_ARGB32);
    image.fill(QColor(12, 200, 90));
    references->SetImage(image);
    const size_t undo_before = canvas->History().UndoSteps();
    auto* view = references->findChild<QWidget*>(QStringLiteral("imageView"));
    const QPointF pos = references->ViewPointOf(QPointF());
    int picked = 0;
    QObject::connect(references, &reference_window::colorPicked, references, [&](Color32 color) {
        ++picked;
        assert(color == Color32(12, 200, 90, 255));
    });
    const auto click = [&](Qt::KeyboardModifiers modifiers) {
        QMouseEvent press(QEvent::MouseButtonPress, pos, view->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, modifiers);
        QApplication::sendEvent(view, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, view->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, modifiers);
        QApplication::sendEvent(view, &release);
    };
    click(Qt::AltModifier);
    assert(picked == 0);
    click(Qt::ControlModifier);
    assert(picked == 1 && canvas->History().UndoSteps() == undo_before);
    assert(canvas->ActiveToolId() == before);

    std::cout << "[PASS] ReferenceEyedropperUi" << std::endl;
    return 0;
}
