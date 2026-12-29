// F51b — clique com o botão direito no canvas abre o menu da FOLHA (espelhar/girar o documento),
// pelo mesmo caminho do menu Imagem: um passo de desfazer, a arte muda e a vista não.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QTimer>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 860;
constexpr int kMenuOpenDelayMs = 10;
constexpr int kMenuSafetyCloseMs = 400;
constexpr int kRightDragPx = 24;
constexpr Color32 kRed(255, 0, 0, 255);

void SendMouse(CanvasWidget& widget, QEvent::Type type, const QPoint& pos,
               Qt::MouseButton button, Qt::MouseButtons buttons) {
    QMouseEvent event(type, QPointF(pos), QPointF(widget.mapToGlobal(pos)),
                      button, buttons, Qt::NoModifier);
    QApplication::sendEvent(&widget, &event);
}

void RightClick(CanvasWidget& widget, const QPoint& pos) {
    SendMouse(widget, QEvent::MouseButtonPress, pos, Qt::RightButton, Qt::RightButton);
    SendMouse(widget, QEvent::MouseButtonRelease, pos, Qt::RightButton, Qt::NoButton);
}

QAction* FindMenuAction(QMenu& menu, const QString& text) {
    for (QAction* action : menu.actions()) {
        if (action->text() == text) {
            return action;
        }
    }
    return nullptr;
}

void TestRightClickOpensTheSheetMenu() {
    std::cout << "[1] Clique direito abre o menu e Espelhar na Horizontal vira a folha" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    auto canvas = window.ActiveCanvas();
    CanvasWidget* widget = window.GetCanvasWidget();
    assert(canvas && widget);
    const int32_t w = canvas->Width();
    const int32_t h = canvas->Height();
    assert(w != h);   // retangular: o giro troca as dimensões
    Layer* layer = canvas->ActiveLayer();
    layer->Grid().SetPixel(3, 5, kRed);
    layer->BumpRevision();
    const size_t undo_before = widget->History().UndoSteps();
    const bool view_flipped_before = widget->IsHorizontalFlipped();

    bool menu_seen = false;
    bool flip_found = false;
    bool rotate_found = false;
    // O menu é modal (exec): o teste age de dentro do laço dele. O segundo timer é só rede de
    // segurança — se o popup não subir, fecha para o teste falhar em vez de travar.
    QTimer::singleShot(kMenuOpenDelayMs, &window, [&]() {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu) {
            return;
        }
        menu_seen = true;
        QAction* flip = FindMenuAction(*menu, "Espelhar Canvas na Horizontal");
        flip_found = flip != nullptr;
        rotate_found = FindMenuAction(*menu, "Girar Canvas 90° Horário") != nullptr &&
                       FindMenuAction(*menu, "Girar Canvas 90° Anti-horário") != nullptr &&
                       FindMenuAction(*menu, "Girar Canvas 180°") != nullptr;
        if (flip) {
            flip->trigger();
        }
    });
    QTimer::singleShot(kMenuSafetyCloseMs, &window, []() {
        if (QWidget* popup = QApplication::activePopupWidget()) {
            popup->close();
        }
    });

    RightClick(*widget, widget->rect().center());
    QApplication::processEvents();

    assert(menu_seen && "o clique direito não abriu o menu de contexto");
    assert(flip_found && "o menu não tem a ação Espelhar na Horizontal");
    assert(rotate_found && "o menu não tem as ações de girar");
    assert(canvas->ActiveLayer()->Grid().GetPixel(w - 1 - 3, 5) == kRed);
    assert(canvas->Width() == w && canvas->Height() == h);
    assert(widget->History().UndoSteps() == undo_before + 1);
    assert(widget->IsHorizontalFlipped() == view_flipped_before);   // a vista não muda

    widget->Undo();
    QApplication::processEvents();
    assert(canvas->ActiveLayer()->Grid().GetPixel(3, 5) == kRed);
}

void TestDragAndLeftClickDoNotOpenTheMenu() {
    std::cout << "[2] Arrastar com o direito e clicar com o esquerdo não abrem o menu" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    CanvasWidget* widget = window.GetCanvasWidget();
    assert(widget);
    // A janela liga o sinal ao menu modal; aqui interessa só quando o sinal sai.
    QObject::disconnect(widget, &CanvasWidget::canvasContextMenuRequested,
                        &window, &StartMain::ShowCanvasContextMenu);
    int requested = 0;
    QObject::connect(widget, &CanvasWidget::canvasContextMenuRequested, &window,
                     [&requested](const QPoint&) { ++requested; });

    const QPoint start = widget->rect().center();
    RightClick(*widget, start);
    QApplication::processEvents();
    assert(requested == 1 && "o clique direito não pediu o menu");

    // Arrastar (o mesmo gesto que o botão inferior da caneta pode fazer) não é clique.
    const QPoint end = start + QPoint(kRightDragPx, 0);
    SendMouse(*widget, QEvent::MouseButtonPress, start, Qt::RightButton, Qt::RightButton);
    SendMouse(*widget, QEvent::MouseMove, end, Qt::NoButton, Qt::RightButton);
    SendMouse(*widget, QEvent::MouseButtonRelease, end, Qt::RightButton, Qt::NoButton);
    QApplication::processEvents();
    assert(requested == 1 && "arrastar com o direito abriu o menu");

    SendMouse(*widget, QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    SendMouse(*widget, QEvent::MouseButtonRelease, start, Qt::LeftButton, Qt::NoButton);
    QApplication::processEvents();
    assert(requested == 1 && "o clique esquerdo abriu o menu");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);
    TestRightClickOpensTheSheetMenu();
    TestDragAndLeftClickDoNotOpenTheMenu();
    std::cout << "CanvasContextMenu: todos os testes passaram." << std::endl;
    return 0;
}
