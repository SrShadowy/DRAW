// O sistema encerra a sessão com desenho não salvo: a cópia de recuperação sai na hora, sem pergunta,
// e a janela fecha sem apagá-la.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QApplication>
#include <QFile>
#include <QMouseEvent>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void SendMouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    StartMain window;
    window.show();
    QApplication::processEvents();

    // Com a caneta ainda na mesa: o traço aberto entra na cópia.
    CanvasWidget& canvas = *window.GetCanvasWidget();
    canvas.SetActiveTool(ToolId::Pen);
    const QPointF middle = QRectF(canvas.rect()).center();
    SendMouse(canvas, QEvent::MouseButtonPress, middle, Qt::LeftButton);
    SendMouse(canvas, QEvent::MouseMove, middle + QPointF(40, 10), Qt::LeftButton);
    assert(window.GetBrushEngine().IsInStroke());

    window.SaveBeforeSessionEnds();
    assert(!window.GetBrushEngine().IsInStroke());
    assert(window.GetAutosaveManager()->PendingSnapshots() == 0);
    const std::vector<RecoveryDocument> kept = window.GetAutosaveManager()->GetRecoveryDocuments();
    assert(kept.size() == 1);
    assert(QFile::exists(kept.front().autosave_path));

    // Desligamento cancelado por outro programa: a sessão segue e a janela ainda é a de sempre.
    assert(!window.SessionOver());

    // Desligamento de verdade: o Qt avisa e manda fechar tudo. Nada pergunta, nada apaga a cópia.
    assert(QMetaObject::invokeMethod(&app, "aboutToQuit", Qt::DirectConnection));
    assert(window.SessionOver());
    assert(window.close());
    assert(QApplication::activeModalWidget() == nullptr);
    assert(QFile::exists(kept.front().autosave_path));
    assert(window.GetAutosaveManager()->GetRecoveryDocuments().size() == 1);

    window.GetAutosaveManager()->OnCleanShutdown();
    std::cout << "SessionEnd: todos os testes passaram." << std::endl;
    return 0;
}
