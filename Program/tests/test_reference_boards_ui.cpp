// F69 — a janela de referências nova: quadros em abas guardados no disco (o board.json de antes é o
// primeiro), desfazer próprio, puxadores na imagem, arrumar, e a janela presa num canto do desenho.
#include "../src/io/background_save.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/dialogs/reference_arrange.hpp"
#include "../src/ui/dialogs/reference_window.h"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/theme_switch.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

QImage Solid(int w, int h, const QColor& color) {
    QImage image(w, h, QImage::Format_ARGB32);
    image.fill(color);
    return image;
}

bool Near(double a, double b, double slack = 1e-6) {
    return std::abs(a - b) <= slack;
}

template <typename Condition>
bool WaitFor(Condition done) {
    constexpr int kLimitMs = 5000;
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < kLimitMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

void Mouse(QWidget& target, QEvent::Type type, const QPointF& pos, Qt::KeyboardModifiers modifiers = {}) {
    const bool release = type == QEvent::MouseButtonRelease;
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, pos, target.mapToGlobal(pos), button, release ? Qt::NoButton : Qt::LeftButton, modifiers);
    QApplication::sendEvent(&target, &event);
}

void Drag(QWidget& target, const QPointF& from, const QPointF& to, Qt::KeyboardModifiers modifiers = {}) {
    Mouse(target, QEvent::MouseButtonPress, from, modifiers);
    Mouse(target, QEvent::MouseMove, (from + to) / 2, modifiers);
    Mouse(target, QEvent::MouseMove, to, modifiers);
    Mouse(target, QEvent::MouseButtonRelease, to, modifiers);
}

QWidget& Child(QWidget& window, const char* name) {
    auto* child = window.findChild<QWidget*>(QLatin1String(name));
    assert(child);
    return *child;
}

QStringList Files(const QString& folder, const char* pattern) {
    BackgroundSave::Shared().Wait();
    return QDir(folder).entryList({QLatin1String(pattern)}, QDir::Files);
}

void TestBoardsOnDisk() {
    std::cout << "[1] o quadro antigo vira a primeira aba; cada aba guarda o seu e apagar limpa o disco" << std::endl;
    QTemporaryDir dir;
    const QString folder = dir.filePath("references");
    {   // como um DRAW anterior gravava: só o board.json
        ReferenceBoard board;
        (void)board.Add(Solid(20, 10, Qt::red), QPointF(5, 6));
        ReferenceBoardStore(folder).Post(board, ReferenceView{2, 0, QPointF(3, 4)});
    }
    QByteArray before;
    {
        BackgroundSave::Shared().Wait();
        QFile old(QDir(folder).filePath("board.json"));
        assert(old.open(QIODevice::ReadOnly));
        before = old.readAll();
        reference_window window;
        window.KeepBoardIn(folder);
        assert(window.ImageCount() == 1 && Near(window.Zoom(), 2) && Near(window.Pan().x(), 3));
        auto& tabs = static_cast<QTabBar&>(Child(window, "referenceTabs"));
        assert(tabs.count() == 1);

        window.NewBoard();
        assert(tabs.count() == 2 && tabs.currentIndex() == 1 && window.ImageCount() == 0);
        window.AddImage(Solid(8, 8, Qt::green));
        window.AddImage(Solid(8, 8, Qt::blue));
        window.RenameBoard(1, "Luz & sombra");
        // A fonte do sistema pode não caber e o fim vira "…"; o nome inteiro fica na dica.
        assert(tabs.tabText(1).startsWith("Luz && ") && tabs.tabToolTip(1) == "Luz &amp; sombra");
        tabs.setCurrentIndex(0);   // trocar antes da gravação automática também guarda
        assert(window.ImageCount() == 1);
        tabs.moveTab(1, 0);
        assert(window.Shelf()->Active() == 1 && window.ImageCount() == 1);
    }
    BackgroundSave::Shared().Wait();
    QFile old(QDir(folder).filePath("board.json"));
    assert(old.open(QIODevice::ReadOnly) && old.readAll() == before);   // nada mudou nele
    old.close();

    reference_window window;
    window.KeepBoardIn(folder);
    assert(window.Shelf()->Boards().size() == 2 && window.Shelf()->Boards()[0].name == "Luz & sombra");
    assert(window.Shelf()->Active() == 1 && window.ImageCount() == 1);
    window.OpenBoard(0);
    assert(window.ImageCount() == 2 && !window.CanUndo());
    assert(Files(folder, "*.png").size() == 3);
    window.MoveImage(0, QPointF(1, 1));   // com uma gravação na espera
    window.RemoveBoard(0);
    assert(window.ImageCount() == 1 && Files(folder, "*.png").size() == 1 && Files(folder, "board-*.json").isEmpty());
    window.RemoveBoard(0);   // o último não sai
    assert(window.Shelf()->Boards().size() == 1 && window.ImageCount() == 1);
}

void TestDamagedList() {
    std::cout << "[2] lista estragada: os quadros da pasta aparecem do mesmo jeito" << std::endl;
    QTemporaryDir dir;
    const QString folder = dir.path();
    {
        reference_window window;
        window.KeepBoardIn(folder);
        window.AddImage(Solid(8, 8, Qt::red));
        window.NewBoard();
        window.AddImage(Solid(8, 8, Qt::blue));
    }
    assert(Files(folder, "board*.json").size() == 3);
    QFile list(QDir(folder).filePath("boards.json"));
    assert(list.open(QIODevice::WriteOnly | QIODevice::Truncate) && list.write("{\"boards\": [") > 0);
    list.close();
    const ReferenceShelf shelf(folder);
    assert(shelf.Boards().size() == 2 && shelf.Boards()[0].name != shelf.Boards()[1].name);
}

void TestHandsOnImage() {
    std::cout << "[3] arrastar, esticar pelo canto, girar e desfazer tudo" << std::endl;
    reference_window window;
    window.resize(600, 500);
    window.show();
    QApplication::processEvents();
    window.AddImage(Solid(100, 60, Qt::red), QPointF());
    QWidget& view = Child(window, "imageView");
    const auto item = [&window]() { return window.Board().At(0); };

    Drag(view, window.ViewPointOf(QPointF()), window.ViewPointOf(QPointF(30, 20)));
    assert(Near(item().center.x(), 30) && Near(item().center.y(), 20));

    // O canto de baixo à direita estica; o oposto não sai do lugar.
    const QPointF still = ReferenceCorner(item(), 0);
    const QPointF pulled = window.Grips()->corners[2];
    Drag(view, pulled, pulled + (pulled - window.ViewPointOf(still)));
    assert(Near(item().scale, 2) && Near(QLineF(ReferenceCorner(item(), 0), still).length(), 0));

    // A bolinha: levada de baixo para o lado esquerdo, a imagem dá um quarto de volta.
    const QPointF middle = window.ViewPointOf(item().center);
    const double reach = window.Grips()->turn.y() - middle.y();
    Drag(view, window.Grips()->turn, middle - QPointF(reach, 1));
    assert(Near(item().rotation_deg, 90));   // perto do ângulo reto, gruda
    Drag(view, window.Grips()->turn, middle + QPointF(-reach, -reach / 2), Qt::ShiftModifier);
    assert(Near(std::fmod(item().rotation_deg, 15), 0) && !Near(item().rotation_deg, 90));

    Mouse(view, QEvent::MouseButtonPress, middle);   // um clique só não é passo do desfazer
    Mouse(view, QEvent::MouseButtonRelease, middle);
    window.Undo();
    assert(Near(item().rotation_deg, 90));
    window.Undo();
    window.Undo();
    assert(Near(item().scale, 1) && Near(item().center.x(), 30));
    window.Undo();
    assert(Near(item().center.x(), 0));
    window.Redo();
    assert(Near(item().center.x(), 30));
    window.SelectImage(0);
    window.RemoveSelectedImage();
    assert(window.ImageCount() == 0);
    window.Undo();
    assert(window.ImageCount() == 1 && item().image.pixelColor(2, 2) == QColor(Qt::red));
}

void TestArrange() {
    std::cout << "[4] arrumar: fileiras sem sobrepor, na ordem da tela, e de novo não muda nada" << std::endl;
    ReferenceBoard board;
    const QSize sizes[] = {{400, 300}, {200, 600}, {900, 300}, {300, 300}, {640, 480}, {100, 900}, {500, 250}};
    for (const QSize& size : sizes) {
        (void)board.Add(Solid(size.width(), size.height(), Qt::gray), QPointF(40.0 * static_cast<double>(board.Count()), 0));
        board.Rotate(board.Count() - 1, 12);
    }
    ArrangeReferences(board, 1.2);
    for (size_t a = 0; a < board.Count(); ++a) {
        assert(Near(board.At(a).rotation_deg, 0));
        for (size_t b = a + 1; b < board.Count(); ++b) {
            assert(!board.ItemBounds(a).intersects(board.ItemBounds(b)));
        }
    }
    const QRectF all = board.Bounds();
    assert(all.width() / all.height() > 0.5 && all.width() / all.height() < 3);
    const ReferenceBoard once = board;
    ArrangeReferences(board, 1.2);
    for (size_t i = 0; i < board.Count(); ++i) {
        assert(Near(QLineF(once.At(i).center, board.At(i).center).length(), 0, 1e-3));
        assert(Near(once.At(i).scale, board.At(i).scale, 1e-6));
    }
    ReferenceBoard empty;
    ArrangeReferences(empty, 1);
}

// Dentro da janela inteira: presa num canto, acompanha o tamanho, recolhe, solta e lembra.
void TestDock() {
    std::cout << "[5] presa no canto do desenho: encaixa, acompanha, recolhe e volta como estava" << std::endl;
    StartMain main;
    main.resize(1600, 800);   // com a fonte do Wine as colunas são mais largas
    main.show();
    QApplication::processEvents();
    main.ToggleReferenceWindow();
    QApplication::processEvents();
    reference_window& window = *main.GetReferenceWindow();
    assert(window.IsDocked() && !window.isWindow() && window.isVisible());
    CanvasWidget& canvas = *main.GetCanvasWidget();
    const auto area = [&]() { return QRect(canvas.mapTo(&main, QPoint()), canvas.size()); };
    constexpr int gap = ReferenceDock::kCornerGapPx;
    assert(WaitFor([&] { return window.geometry().right() == area().right() - gap && window.y() == area().top() + gap; }));

    QWidget& header = Child(window, "header");
    const QPointF grab(header.width() / 2.0, header.height() / 2.0);
    const QPointF goal = QPointF(area().bottomLeft()) + QPointF(30, 10.0 - window.height()) - QPointF(window.pos()) + grab;
    Drag(header, grab, goal);
    assert(window.x() == area().left() + gap && window.geometry().bottom() == area().bottom() - gap);
    main.resize(1500, 720);
    assert(WaitFor([&] { return window.geometry().bottom() == area().bottom() - gap; }));

    std::cout << "[6] estica pela beirada e respeita o mínimo" << std::endl;
    const QSize size = window.size();
    Drag(window, QPointF(window.width() - 2, 100), QPointF(window.width() + 58, 100));
    assert(window.width() == size.width() + 60 && window.height() == size.height());
    Drag(window, QPointF(100, 2), QPointF(100, 5000));
    assert(window.height() == ReferenceDock::kMinSize.height());

    Drag(window, QPointF(window.width() - 2, 100), QPointF(5 - window.width(), 100));
    assert(window.width() == ReferenceDock::kMinSize.width() && window.minimumSizeHint().width() <= window.width());
    auto& add = static_cast<QAbstractButton&>(Child(window, "btnAdd"));
    assert(add.text().isEmpty() && add.width() > 0);   // estreita: só o ícone
    Drag(window, QPointF(window.width() - 2, 100), QPointF(window.width() + 120, 100));
    assert(!add.text().isEmpty());

    std::cout << "[7] Ctrl+Z com o quadro em uso é do quadro; o desenho fica quieto" << std::endl;
    window.AddImage(Solid(40, 40, Qt::red), QPointF());
    const size_t images = window.ImageCount();
    Child(window, "imageView").setFocus();
    QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
    QApplication::sendEvent(QApplication::focusWidget(), &undo);
    assert(window.ImageCount() == images - 1);

    std::cout << "[8] solta do alfinete recolhe; passar por cima abre" << std::endl;
    auto& keep = static_cast<QAbstractButton&>(Child(window, "btnKeepOpen"));
    keep.click();
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(&window, &leave);
    assert(WaitFor([&] { return window.Dock()->Collapsed(); }));
    assert(window.height() < ReferenceDock::kMinSize.height() / 2);
    assert(window.geometry().bottom() == area().bottom() - gap);
    QEvent enter(QEvent::Enter);
    QApplication::sendEvent(&window, &enter);
    assert(!window.Dock()->Collapsed() && Child(window, "imageView").isVisible());

    std::cout << "[9] numa janela separada e de volta; a próxima abertura lembra" << std::endl;
    window.SetDocked(false);
    assert(window.isWindow() && window.isVisible() && !keep.isVisible());
    window.SetDocked(true);
    assert(!window.isWindow() && window.isVisible() && window.x() == area().left() + gap);
    window.SetDocked(false);
    reference_window next;
    next.KeepBoardIn(window.Shelf()->Folder());
    next.OfferDock(main, canvas);
    assert(!next.IsDocked() && next.Dock()->Where().corner == Qt::BottomLeftCorner && !next.Dock()->Where().keep_open);
}

// Não confere nada: com DRAW_TEST_SHOTS=<pasta>, grava a janela em cada interface, para olhar.
void ShootInterfaces() {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (folder.isEmpty()) {
        return;
    }
    StartMain main;
    main.resize(1440, 900);
    main.show();
    QApplication::processEvents();
    main.ToggleReferenceWindow();
    reference_window& window = *main.GetReferenceWindow();
    window.SetDocked(true);
    window.SetImage(QImage());
    const auto shoot = [&](const QString& name) {
        QApplication::processEvents();
        QApplication::processEvents();
        main.grab().save(QDir(folder).filePath(QStringLiteral("referencias_%1.png").arg(name)));
    };
    shoot("vazia");
    const QSize sizes[] = {{400, 300}, {220, 400}, {500, 260}, {300, 300}};
    for (const QSize& size : sizes) {
        QImage picture(size, QImage::Format_RGB32);
        QPainter painter(&picture);
        QLinearGradient sky(0, 0, 0, size.height());
        sky.setColorAt(0, QColor::fromHsv(size.width() % 360, 160, 120));
        sky.setColorAt(1, QColor::fromHsv(size.height() % 360, 140, 240));
        painter.fillRect(picture.rect(), sky);
        painter.end();
        window.AddImage(picture);
    }
    const QStringList own = QDir(folder).entryList({"*.webp"}, QDir::Files);
    for (const QString& file : own) window.AddImage(QImage(QDir(folder).filePath(file)));
    window.ArrangeImages();
    window.SelectImage(1);
    shoot("classico");
    for (int i = 0; i < 5; ++i) window.NewBoard();
    window.RenameBoard(5, "Um nome bem comprido para o quadro de cabelos");
    shoot("muitas_abas");
    while (window.Shelf()->Boards().size() > 1) window.RemoveBoard(window.Shelf()->Boards().size() - 1);
    window.SelectImage(1);
    for (const char* request : {"estudio", "essencial", "imersivo"}) {
        assert(Zones::InstallInterface(main, request));
        shoot(request);
    }
    assert(Zones::SwitchLightDark());
    shoot("claro");
    window.SetDocked(false);
    QApplication::processEvents();
    window.grab().save(QDir(folder).filePath("referencias_solta.png"));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    TestBoardsOnDisk();
    TestDamagedList();
    TestHandsOnImage();
    TestArrange();
    TestDock();
    ShootInterfaces();
    std::cout << "[PASS] ReferenceBoardsUi" << std::endl;
    return 0;
}
