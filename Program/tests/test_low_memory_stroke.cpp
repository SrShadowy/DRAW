// Falta memória no meio do traço, na janela de verdade: o programa continua, o traço termina com o que
// já estava pintado, o histórico encolhe e o aviso aparece. Processo próprio: ele limita a memória de
// si mesmo. Só no Linux, que tem esse limite por processo (setrlimit).
#include "../src/core/base/memory_reserve.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QApplication>
#include <QMessageBox>
#include <QMouseEvent>
#include <cassert>
#include <cstdlib>
#include <iostream>
#if defined(__linux__)
#include <fstream>
#include <sys/resource.h>
#include <unistd.h>
#endif

using namespace Draw;

namespace {

#if defined(__linux__)

constexpr const char* kThreadStackEnv = "OMP_STACKSIZE";
constexpr int kSheetPx = 9000;
constexpr double kBrushPx = 1500;
constexpr rlim_t kRoomLeft = rlim_t{60} * 1024 * 1024;   // além do que o programa já usa

void SendMouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
    QApplication::processEvents();
}

rlim_t AddressSpaceInUse() {
    rlim_t pages = 0;
    std::ifstream("/proc/self/statm") >> pages;
    return pages * static_cast<rlim_t>(sysconf(_SC_PAGESIZE));
}

// Traços lado a lado até a reserva ser usada. false = a memória nunca faltou.
bool PaintUntilMemoryRunsOut(StartMain& window) {
    constexpr int kRows = 8;
    constexpr int kSteps = 60;
    CanvasWidget& canvas = *window.GetCanvasWidget();
    for (int row = 0; row < kRows; ++row) {
        const double y = canvas.height() * (row + 0.5) / kRows;
        SendMouse(canvas, QEvent::MouseButtonPress, QPointF(5, y), Qt::LeftButton);
        for (int i = 1; i <= kSteps; ++i) {
            SendMouse(canvas, QEvent::MouseMove, QPointF(canvas.width() * i / kSteps, y), Qt::LeftButton);
            if (window.findChild<QMessageBox*>()) {
                return true;
            }
        }
        SendMouse(canvas, QEvent::MouseButtonRelease, QPointF(canvas.width(), y), Qt::NoButton);
    }
    return false;
}

void TestStrokeSurvives() {
    StartMain window;
    window.show();
    QApplication::processEvents();
    CanvasWidget& canvas = *window.GetCanvasWidget();
    canvas.ResizeCanvas(kSheetPx, kSheetPx, CanvasAnchor::Center, 300.0);
    canvas.SetActiveTool(ToolId::Pen);
    BrushParams params;
    params.size = kBrushPx;
    window.GetBrushEngine().SetParams(params);
    window.GetBrushEngine().SetStabilizerLevel(0);
    canvas.SetZoom(static_cast<float>(canvas.height()) / kSheetPx);
    // Um traço antes do limite: as threads e os recursos de tela já existem quando ele entra.
    SendMouse(canvas, QEvent::MouseButtonPress, QPointF(20, 20), Qt::LeftButton);
    SendMouse(canvas, QEvent::MouseMove, QPointF(60, 20), Qt::LeftButton);
    SendMouse(canvas, QEvent::MouseButtonRelease, QPointF(60, 20), Qt::NoButton);

    assert(MemoryReserve::Arm());
    rlimit before{};
    getrlimit(RLIMIT_AS, &before);
    rlimit limited = before;
    limited.rlim_cur = AddressSpaceInUse() + kRoomLeft;
    assert(setrlimit(RLIMIT_AS, &limited) == 0);
    const bool ran_out = PaintUntilMemoryRunsOut(window);
    assert(setrlimit(RLIMIT_AS, &before) == 0);

    assert(ran_out);
    assert(!window.GetBrushEngine().IsInStroke());
    assert(canvas.History().CanUndo());
    // Com memória de volta, tudo continua funcionando.
    assert(MemoryReserve::Arm());
    const size_t steps = canvas.History().UndoSteps();
    delete window.findChild<QMessageBox*>();
    SendMouse(canvas, QEvent::MouseButtonRelease, QPointF(20, 20), Qt::NoButton);
    SendMouse(canvas, QEvent::MouseButtonPress, QPointF(30, 200), Qt::LeftButton);
    SendMouse(canvas, QEvent::MouseMove, QPointF(80, 200), Qt::LeftButton);
    SendMouse(canvas, QEvent::MouseButtonRelease, QPointF(80, 200), Qt::NoButton);
    assert(canvas.History().UndoSteps() == steps + 1);
    window.GetAutosaveManager()->OnCleanShutdown();
}

#endif

} // namespace

int main(int argc, char** argv) {
#if defined(__linux__)
    // O limite conta endereço reservado, e cada thread do OpenMP reserva 8 MB de pilha: com isso o
    // que faltaria seriam as threads. A pilha menor só vale para um processo que já nasce com ela.
    if (!std::getenv(kThreadStackEnv)) {
        setenv(kThreadStackEnv, "256k", 1);
        execl("/proc/self/exe", argv[0], "LowMemoryStroke", static_cast<char*>(nullptr));
        return 1;
    }
#endif
    QApplication app(argc, argv);
#if defined(__linux__)
    TestStrokeSurvives();
    std::cout << "LowMemoryStroke: todos os testes passaram." << std::endl;
#else
    std::cout << "LowMemoryStroke: sem limite de memória por processo aqui; nada a conferir." << std::endl;
#endif
    return 0;
}
