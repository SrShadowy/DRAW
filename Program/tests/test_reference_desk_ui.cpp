// F69, parte 2 — o que se faz com cada referência (espelhar, P&B, recortar, notas, riscos) e as soltas
// em volta do desenho: acompanham a vista, se ligam a um pedaço dele, fixam na tela, aceitam a caneta
// sem riscar o desenho e voltam com o arquivo. Com DRAW_TEST_SHOTS=<pasta>, grava imagens para olhar.
#include "../src/io/background_save.hpp"
#include "../src/ui/canvas/canvas_display_filter.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/dialogs/reference_window_io.hpp"
#include "../src/ui/dialogs/reference_window.h"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/theme_switch.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/references/reference_card.hpp"
#include "../src/ui/references/reference_desk.hpp"
#include "../src/ui/references/reference_detail.hpp"
#include "canvas_pixel_hash.hpp"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QSet>
#include <QSlider>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <QWheelEvent>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

// Esquerda vermelha, direita azul: dá para ver o espelho e o recorte.
QImage TwoHalves(int w, int h) {
    QImage image(w, h, QImage::Format_RGB32);
    image.fill(Qt::red);
    QPainter(&image).fillRect(w / 2, 0, w - w / 2, h, Qt::blue);
    return image;
}

bool Near(double a, double b, double slack = 1e-6) {
    return std::abs(a - b) <= slack;
}

bool Near(const QPointF& a, const QPointF& b, double slack = 1e-6) {
    return QLineF(a, b).length() <= slack;
}

void Mouse(QWidget& target, QEvent::Type type, const QPointF& pos, Qt::MouseButton pressed = Qt::LeftButton) {
    const bool release = type == QEvent::MouseButtonRelease;
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : pressed;
    QMouseEvent event(type, pos, target.mapToGlobal(pos), button, release ? Qt::NoButton : pressed, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

void Pen(QWidget& target, QEvent::Type type, const QPointF& pos) {
    const auto* device = QPointingDevice::primaryPointingDevice();
    const Qt::MouseButton button = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons held = type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton;
    QTabletEvent event(type, device, pos, target.mapToGlobal(pos), 0.6, 0, 0, 0, 0, 0, Qt::NoModifier, button, held);
    QApplication::sendEvent(&target, &event);
}

// Aperta no cartão e arrasta por pontos do canvas, na tela.
void DragCard(CanvasWidget& canvas, ReferenceCard& card, const QPointF& from, const QPointF& to, bool pen = false) {
    const auto local = [&](const QPointF& pos) { return card.mapFromGlobal(canvas.mapToGlobal(pos)); };
    const auto send = [&](QEvent::Type mouse, QEvent::Type tablet, const QPointF& pos) {
        pen ? Pen(card, tablet, local(pos)) : Mouse(card, mouse, local(pos));
    };
    send(QEvent::MouseButtonPress, QEvent::TabletPress, from);
    send(QEvent::MouseMove, QEvent::TabletMove, (from + to) / 2);
    send(QEvent::MouseMove, QEvent::TabletMove, to);
    send(QEvent::MouseButtonRelease, QEvent::TabletRelease, to);
}

QWidget& Child(QWidget& window, const char* name) {
    auto* child = window.findChild<QWidget*>(QLatin1String(name));
    assert(child);
    return *child;
}

QColor At(const ReferenceItem& item, double u, double v) {
    return ReferenceColorAt(item, QPointF(u, v));
}

void TestItem() {
    std::cout << "[1] espelhar, P&B e recortar só mudam o jeito de ver; inteira de novo volta ao lugar" << std::endl;
    ReferenceBoard board;
    (void)board.Add(TwoHalves(100, 60), QPointF(10, 20));
    ReferenceItem item = board.At(0);
    item.scale = 2;
    item.rotation_deg = 30;
    item.link = QRectF(0, 0, 50, 30);
    const ReferenceItem before = item;
    item.mirrored = true;
    assert(At(item, 0.1, 0.5) == QColor(Qt::blue) && At(item, 0.9, 0.5) == QColor(Qt::red));

    const QPointF kept_corner = ReferencePointAt(item, QPointF(0.5, 0));
    CropReference(item, QRectF(0.5, 0, 0.5, 1));   // à vista, a metade vermelha
    assert(item.crop == QRectF(0, 0, 50, 60) && At(item, 0.5, 0.5) == QColor(Qt::red));
    assert(Near(ReferencePointAt(item, QPointF(0, 0)), kept_corner) && Near(item.link.x(), 25) && Near(item.link.width(), 25));
    UncropReference(item);
    assert(item.crop.isNull() && Near(item.center, before.center) && Near(item.link.x(), 0) && Near(item.link.width(), 50));
    CropReference(item, QRectF(0, 0, 0.001, 0.5));   // pequeno demais: nada
    assert(item.crop.isNull());

    SetReferenceGray(item, true);
    const QColor gray = At(item, 0.9, 0.5);
    assert(gray.red() == gray.green() && gray.green() == gray.blue() && gray.red() > 0);
    assert(item.gray.depth() == 8 && item.image.cacheKey() == before.image.cacheKey());
    SetReferenceGray(item, false);

    const QPointF uv(0.25, 0.75);
    const QPointF still = item.inner_at + uv / item.inner_zoom;
    ZoomInsideReference(item, 3, uv);
    assert(Near(item.inner_at + uv / item.inner_zoom, still));
    ZoomInsideReference(item, 0.01, uv);
    assert(item.inner_zoom == 1 && item.inner_at == QPointF());

    const QList<QColor> palette = ReferencePalette(before, 5);
    assert(palette.size() == 2 && palette.contains(QColor(Qt::red)) && palette.contains(QColor(Qt::blue)));
}

void TestBoardEdits() {
    std::cout << "[2] no quadro: os botões da imagem, nota, risco e recorte, desfeitos e guardados" << std::endl;
    QTemporaryDir dir;
    {
        reference_window window;
        window.resize(600, 500);
        window.show();
        window.KeepBoardIn(dir.path());
        window.AddImage(TwoHalves(200, 100), QPointF());
        QApplication::processEvents();
        QWidget& view = Child(window, "imageView");
        assert(Child(window, "referenceItemBar").isVisible());

        window.Act(ReferenceAction::Mirror);
        window.Act(ReferenceAction::Gray);
        window.Act(ReferenceAction::Crop);
        Mouse(view, QEvent::MouseButtonPress, window.ViewPointOf(QPointF(-100, -50)));
        Mouse(view, QEvent::MouseMove, window.ViewPointOf(QPointF(0, 50)));
        Mouse(view, QEvent::MouseButtonRelease, window.ViewPointOf(QPointF(0, 50)));
        assert(Near(window.Board().At(0).crop.width(), 100, 1) && Near(window.Board().At(0).crop.x(), 100, 1));
        assert(Near(window.Board().At(0).center.x(), -50, 1));

        auto& scribble = static_cast<QAbstractButton&>(Child(window, "btnScribble"));
        scribble.click();
        Mouse(view, QEvent::MouseButtonPress, QPointF(40, 40));
        Mouse(view, QEvent::MouseMove, QPointF(80, 60));
        Mouse(view, QEvent::MouseButtonRelease, QPointF(80, 60));
        assert(window.Board().Scribbles().size() == 1 && window.ImageCount() == 1);
        assert(window.Board().ScribbleNear(window.BoardPointAt(QPointF(60, 50)), 2) == 0);
        window.Undo();
        assert(window.Board().Scribbles().empty());
        window.Redo();
        scribble.click();

        window.AddNote();
        auto* editor = view.findChild<QPlainTextEdit*>();
        assert(editor && window.ImageCount() == 2);
        const double note_top = window.Board().ItemBounds(1).top();
        editor->setPlainText("Luz da esquerda\ne sombra fria\nno cabelo todo");
        assert(window.Board().At(1).note_size.height() > 60 && Near(window.Board().ItemBounds(1).top(), note_top, 0.01));
        assert(std::abs(editor->height() - ReferenceNoteRoom(window.Board().At(1)).height() * window.Zoom()) <= 2);
        editor->setPlainText("Luz da esquerda");
        QKeyEvent done(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(editor, &done);
        assert(window.Board().At(1).note == "Luz da esquerda");

        window.ArrangeImages();   // a nota e o risco vão para baixo das imagens
        assert(window.Board().ItemBounds(1).top() > window.Board().ItemBounds(0).bottom());
    }
    reference_window again;
    again.KeepBoardIn(dir.path());
    const ReferenceBoard& board = again.Board();
    assert(board.Count() == 2 && board.Scribbles().size() == 1 && board.Scribbles()[0].points.size() == 2);
    assert(board.At(0).mirrored && !board.At(0).gray.isNull() && Near(board.At(0).crop.width(), 100, 1));
    assert(board.At(1).IsNote() && board.At(1).note == "Luz da esquerda");
}

QPointF OnCanvas(CanvasWidget& canvas, const QPointF& screen) {
    const Vec2 at = canvas.MapScreenToCanvas(screen);
    return QPointF(at.x, at.y);
}

void TestDesk() {
    std::cout << "[3] soltas: andam com a vista, mouse e caneta arrastam e o desenho não muda" << std::endl;
    StartMain main;
    main.resize(1280, 800);
    main.show();
    QApplication::processEvents();
    CanvasWidget& canvas = *main.GetCanvasWidget();
    ReferenceDesk& desk = *main.GetReferenceDesk();
    const auto drawing = TestHash::HashCanvasPixels(*canvas.GetCanvas());
    (void)canvas.grab();
    ReferenceBoard source;
    (void)source.Add(TwoHalves(400, 200), QPointF());
    desk.Put(source.At(0));
    assert(desk.Board().Count() == 1 && desk.Card(0)->isVisible() && desk.Bar().isVisible());

    const QPointF first = desk.Card(0)->Item().center;
    const double width = desk.Card(0)->Item().scale;
    canvas.SetZoomAt(static_cast<float>(canvas.ViewportZoom() * 2), first);
    assert(Near(desk.Card(0)->Item().center, first, 0.01) && Near(desk.Card(0)->Item().scale, width * 2, 1e-4));
    canvas.SetRotationDegreesAt(30, first);
    assert(Near(desk.Card(0)->Item().center, first, 0.01) && desk.Card(0)->Item().rotation_deg == 0);   // fica de pé
    canvas.RotateReset();
    canvas.SetZoomAt(static_cast<float>(canvas.ViewportZoom() / 2), first);

    for (const bool pen : {false, true}) {
        const QPointF from = desk.Card(0)->Item().center;
        DragCard(canvas, *desk.Card(0), from, from + QPointF(40, 30), pen);
        assert(Near(desk.Card(0)->Item().center, from + QPointF(40, 30), 0.01));
    }
    const QPointF corner = desk.Card(0)->Grips().corners[2];
    const QPointF still = desk.Card(0)->Grips().corners[0];
    DragCard(canvas, *desk.Card(0), corner, corner + (corner - still) / 2);
    assert(Near(desk.Card(0)->Item().scale, width * 1.5, 1e-3) && Near(desk.Card(0)->Grips().corners[0], still, 0.01));
    assert(TestHash::HashCanvasPixels(*canvas.GetCanvas()) == drawing && !canvas.History().CanUndo());

    std::cout << "[4] a de baixo vem para a frente e continua na mão" << std::endl;
    desk.Put(source.At(0));
    const QPointF below = desk.Card(0)->Item().center - QPointF(0, desk.Card(0)->Item().Size().height() * desk.Card(0)->Item().scale * 0.45);
    ReferenceCard& held = *desk.Card(0);
    DragCard(canvas, held, below, below + QPointF(25, 0));
    assert(desk.Card(1) == &held && desk.Selected() == 1);

    std::cout << "[5] ligar: o mesmo ponto dos dois lados, alças, grade, linhas e por cima" << std::endl;
    desk.Act(ReferenceAction::Link);
    const auto item = [&]() { return desk.Board().At(static_cast<size_t>(desk.Selected())); };
    assert(item().IsLinked() && Near(item().link.width() / item().link.height(), 2, 1e-6));
    QWidget& move = Child(canvas, "referenceLinkMove");
    QWidget& resize = Child(canvas, "referenceLinkResize");
    assert(move.isVisible() && resize.isVisible());
    const QRectF link = item().link;
    Mouse(move, QEvent::MouseButtonPress, QPointF(11, 11));
    Mouse(move, QEvent::MouseMove, QPointF(61, 31));
    Mouse(move, QEvent::MouseButtonRelease, QPointF(11, 11));
    assert(Near(item().link.size().width(), link.width()) && item().link.x() > link.x() && item().link.y() > link.y());
    Mouse(resize, QEvent::MouseButtonPress, QPointF(11, 11));
    Mouse(resize, QEvent::MouseMove, QPointF(41, 11));
    Mouse(resize, QEvent::MouseButtonRelease, QPointF(11, 11));
    assert(item().link.width() > link.width() && Near(item().link.width() / item().link.height(), 2, 1e-6));
    desk.Act(ReferenceAction::Grid);
    desk.Act(ReferenceAction::Overlay);
    desk.Act(ReferenceAction::Line);
    const QPointF center = held.Item().center;
    DragCard(canvas, held, center, center + QPointF(50, 20));
    assert(item().lines.size() == 1 && Near(item().lines[0].p1(), QPointF(0.5, 0.5), 1e-3) && Near(held.Item().center, center));
    desk.Act(ReferenceAction::Line);

    QPointF told(-1, -1);
    QObject::connect(&desk, &ReferenceDesk::pointed, &canvas, [&](const ReferenceItem&, const QPointF& uv) { told = uv; });
    emit canvas.cursorMoved(static_cast<int>(item().link.center().x()), static_cast<int>(item().link.center().y()), 0);
    assert(held.Dot() && Near(*held.Dot(), QPointF(0.5, 0.5), 0.02) && Near(told, *held.Dot()));
    emit canvas.cursorMoved(-500, -500, 0);
    assert(!held.Dot());

    std::cout << "[6] de perto, a ligada que saiu da tela vem para a beirada" << std::endl;
    const ViewState view = canvas.GetViewState();
    desk.Select(-1);
    canvas.SetZoom(8);
    canvas.SetPan(static_cast<float>(desk.Board().At(1).link.center().x()), static_cast<float>(desk.Board().At(1).link.center().y()));
    assert(desk.Card(1)->isVisible() && desk.Card(1)->Item().center.x() < canvas.width() * 0.3);
    assert(canvas.rect().contains(desk.Card(1)->geometry()));
    canvas.ApplyViewState(view);

    std::cout << "[7] fixar: parada na tela, e a roda aproxima dentro dela" << std::endl;
    desk.Select(1);
    desk.Act(ReferenceAction::Pin);
    const QPointF pinned = held.Item().center;
    canvas.SetZoom(3);
    assert(Near(held.Item().center, pinned));
    const QPointF middle = held.mapFromGlobal(canvas.mapToGlobal(pinned));
    const auto wheel = [&](int steps) {
        QWheelEvent event(middle, held.mapToGlobal(middle), {}, QPoint(0, steps), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&held, &event);
    };
    wheel(120);
    assert(item().inner_zoom > 1 && Near(canvas.ViewportZoom(), 3, 1e-4));
    desk.Act(ReferenceAction::Pin);
    wheel(120);
    assert(item().inner_zoom == 1 && canvas.ViewportZoom() > 3.1);   // solta, a roda é do desenho
    canvas.ApplyViewState(view);

    std::cout << "[8] conta-gotas, Ctrl+Z e Delete na mesa" << std::endl;
    Color32 picked;
    QObject::connect(&desk, &ReferenceDesk::colorPicked, &canvas, [&](Color32 color) { picked = color; });
    main.GetToolPanelWidget()->SelectTool(ToolId::Eyedropper);
    const QPointF red = ReferencePointAt(held.Item(), QPointF(0.1, 0.3));
    DragCard(canvas, held, red, red);
    assert(picked == Color32(255, 0, 0));
    main.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    const auto key = [&](Qt::Key code, Qt::KeyboardModifiers modifiers) {
        QKeyEvent event(QEvent::KeyPress, code, modifiers);
        QApplication::sendEvent(&held, &event);
    };
    held.setFocus();
    key(Qt::Key_Delete, Qt::NoModifier);
    assert(desk.Board().Count() == 1);
    desk.Undo();
    assert(desk.Board().Count() == 2);

    std::cout << "[9] do quadro para a mesa arrastando, e de volta" << std::endl;
    main.ToggleReferenceWindow();
    QApplication::processEvents();
    reference_window& window = *main.GetReferenceWindow();
    window.SetImage(TwoHalves(200, 100));
    window.FitToView();
    QWidget& board = Child(window, "imageView");
    const QPointF grab = window.ViewPointOf(QPointF());
    const QPointF outside = board.mapFromGlobal(canvas.mapToGlobal(QPointF(300, canvas.height() - 120)));
    Mouse(board, QEvent::MouseButtonPress, grab);
    Mouse(board, QEvent::MouseMove, outside);
    assert(desk.Carrying() && desk.Board().Count() == 3);
    Mouse(board, QEvent::MouseMove, grab);   // desistiu
    assert(!desk.Carrying() && desk.Board().Count() == 2);
    Mouse(board, QEvent::MouseMove, outside);
    Mouse(board, QEvent::MouseButtonRelease, outside);
    assert(desk.Board().Count() == 3 && !desk.Carrying() && Near(desk.Card(2)->Item().center, QPointF(300, canvas.height() - 120), 0.5));
    assert(window.ImageCount() == 0);   // mudou de lugar, não é cópia
    desk.Act(ReferenceAction::ToBoard);
    assert(desk.Board().Count() == 2 && window.ImageCount() == 1);
    auto* loose = static_cast<ReferenceItemBar&>(Child(window, "referenceItemBar")).Button(ReferenceAction::ToDesk);
    for (int i = 0; i < 4; ++i) {   // clicar várias vezes não faz cópias
        loose->click();
    }
    assert(window.ImageCount() == 0 && desk.Board().Count() == 3);
    desk.Act(ReferenceAction::ToBoard);
    assert(window.ImageCount() == 1 && desk.Board().Count() == 2);

    std::cout << "[10] o Detalhe mostra a referência e o desenho; esconder as soltas" << std::endl;
    desk.Select(1);
    static_cast<QAbstractButton*>(desk.Bar().Button(ReferenceAction::Detail))->click();
    assert(window.Detail() && window.Detail()->isVisible());
    emit canvas.cursorMoved(static_cast<int>(item().link.center().x()), static_cast<int>(item().link.center().y()), 0);
    assert(!window.Detail()->grab().isNull());
    static_cast<QAbstractButton&>(Child(window, "btnDesk")).click();
    assert(!desk.Shown() && !desk.Card(0)->isVisible() && !desk.Bar().isVisible() && !move.isVisible());
    assert(TestHash::HashCanvasPixels(*canvas.GetCanvas()) == drawing);
}

// A mesa só cria os botões dela quando ganha a primeira imagem: antes disso, nada pode depender deles.
void TestButtonsWithNothing() {
    std::cout << "[12] todos os botões com o quadro e a mesa vazios, e com uma nota escolhida" << std::endl;
    StartMain main;
    main.resize(1280, 800);
    main.show();
    main.ToggleReferenceWindow();
    QApplication::processEvents();
    reference_window& window = *main.GetReferenceWindow();
    ReferenceDesk& desk = *main.GetReferenceDesk();
    window.SetImage(QImage());
    assert(desk.Board().Count() == 0);
    auto& detail = static_cast<QAbstractButton&>(Child(window, "btnDetail"));
    const auto press_all = [&]() {
        for (const char* name : {"btnDetail", "btnTones", "btnUndo", "btnArrange", "btnFit", "btnPick", "btnScribble", "btnDesk", "btnKeepOpen"}) {
            auto& button = static_cast<QAbstractButton&>(Child(window, name));
            for (int i = 0; i < 2; ++i) {   // liga e desliga
                button.click();
                QApplication::processEvents();
            }
        }
        for (const ReferenceAction action : {ReferenceAction::Detail, ReferenceAction::Mirror, ReferenceAction::Gray, ReferenceAction::Crop,
                                             ReferenceAction::Whole, ReferenceAction::Link, ReferenceAction::Pin, ReferenceAction::Front}) {
            window.Act(action);
            desk.Act(action);
            QApplication::processEvents();
        }
        detail.setChecked(true);
        assert(!window.Detail()->grab().isNull());
        desk.SetShown(!desk.Shown());
        desk.Undo();
        desk.Redo();
        desk.DropCarried(false);
    };
    press_all();
    window.AddNote();
    press_all();
    desk.SetShown(true);
    detail.setChecked(true);   // aberto antes: a primeira imagem solta já chega com o botão aceso
    ReferenceBoard source;
    (void)source.Add(TwoHalves(40, 20), QPointF());
    desk.Put(source.At(0));
    assert(static_cast<QAbstractButton*>(desk.Bar().Button(ReferenceAction::Detail))->isChecked());
}

void TestUnsavedGoesBack() {
    std::cout << "[15] fechar um desenho sem arquivo devolve as soltas dele ao quadro" << std::endl;
    StartMain main;
    main.show();
    main.ToggleReferenceWindow();
    QApplication::processEvents();
    reference_window& window = *main.GetReferenceWindow();
    ReferenceDesk& desk = *main.GetReferenceDesk();
    window.SetImage(TwoHalves(60, 40));
    window.Act(ReferenceAction::ToDesk);
    desk.Put(ReferenceItem(desk.Board().At(0)));
    assert(window.ImageCount() == 0 && desk.Board().Count() == 2);
    main.close();
    assert(desk.Board().Count() == 0 && window.ImageCount() == 2);
}

QRect InkBox(const QImage& shot) {   // onde há letra na folha amarela
    QRect box;
    for (int y = 0; y < shot.height(); ++y) {
        for (int x = 0; x < shot.width(); ++x) {
            const QRgb px = shot.pixel(x, y);
            if (qRed(px) < 110 && qGreen(px) < 100 && qBlue(px) < 90) {
                box |= QRect(x, y, 1, 1);
            }
        }
    }
    return box;
}

void TestNoteStaysPut() {
    std::cout << "[16] escrever na nota: a folha e a letra iguais às de depois de guardar" << std::endl;
    StartMain main;
    main.resize(1500, 850);
    main.show();
    QApplication::processEvents();
    CanvasWidget& canvas = *main.GetCanvasWidget();
    ReferenceDesk& desk = *main.GetReferenceDesk();
    constexpr int kSlack = 5;   // a letra não é pintada pelo mesmo caminho; só o arredondamento muda
    const QString words("Luz da esquerda, sombra fria no cabelo e reflexo azul");
    for (const double scale : {0.8, 1.0, 1.37}) {   // o último, bem de perto, com a folha no meio da tela
        desk.Put(MakeReferenceNote("TEste", QPointF(), 1));
        const double zoom = canvas.ViewportZoom();
        canvas.SetZoom(zoom * scale);
        if (scale > 1) {
            const QPointF at = desk.Board().At(desk.Board().Count() - 1).center;
            canvas.SetPan(static_cast<float>(at.x()), static_cast<float>(at.y()));
        }
        QApplication::processEvents();
        ReferenceCard& card = *desk.Card(desk.Board().Count() - 1);
        const QRect sheet = card.geometry();
        const double top = card.Item().center.y() - card.Item().note_size.height() * card.Item().scale / 2;
        desk.Act(ReferenceAction::Write);
        auto* editor = canvas.findChild<QPlainTextEdit*>("referenceNoteEditor");
        assert(editor && card.geometry() == sheet && !desk.Bar().isVisible());   // entrar não mexe na folha
        assert(sheet.contains(editor->geometry()));
        editor->setPlainText(words);
        QApplication::processEvents();
        editor->setCursorWidth(0);
        const QRect writing = card.geometry();
        const QRect room = editor->geometry();
        const QRect ink = InkBox(canvas.grab(room).toImage());
        assert(writing.height() > sheet.height() && writing.contains(editor->geometry()));
        QKeyEvent done(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(editor, &done);
        QApplication::processEvents();
        assert(card.geometry() == writing);   // nem sair
        assert(Near(card.Item().center.y() - card.Item().note_size.height() * card.Item().scale / 2, top, 0.01));
        desk.Bar().hide();
        const QRect kept = InkBox(canvas.grab(room).toImage());
        assert(!ink.isEmpty() && std::abs(ink.left() - kept.left()) <= kSlack && std::abs(ink.right() - kept.right()) <= kSlack);
        assert(std::abs(ink.top() - kept.top()) <= kSlack && std::abs(ink.bottom() - kept.bottom()) <= kSlack);
        desk.Undo();   // a escrita inteira de uma vez
        assert(desk.Board().At(desk.Board().Count() - 1).note == "TEste");
        canvas.SetZoom(zoom);
    }
}

// Só os quatro cinzas da vista, em toda a área.
bool OnlyTones(const QImage& shot, const QRect& area) {
    QSet<QRgb> seen;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            seen.insert(shot.pixel(x, y));
        }
    }
    for (const QRgb color : seen) {
        if (qRed(color) != qGreen(color) || qGreen(color) != qBlue(color)) {
            return false;
        }
    }
    return !seen.isEmpty() && seen.size() <= kViewTones;
}

void TestTonesAndNames() {
    std::cout << "[13] em quatro tons: o desenho, as soltas e o quadro, sem tocar na pintura" << std::endl;
    for (int level = 0; level < 256; ++level) {
        const auto v = static_cast<uint8_t>(level);
        const Color32 tone = ToneColor(Color32(v, v, v, 90));
        assert(tone.a == 90 && tone.r == ToneColor(Color32(static_cast<uint8_t>(level / 64 * 64), v, v, 255)).r);
    }
    StartMain main;
    main.resize(1500, 850);
    main.show();
    QApplication::processEvents();
    CanvasWidget& canvas = *main.GetCanvasWidget();
    ReferenceDesk& desk = *main.GetReferenceDesk();
    Layer& layer = *canvas.GetCanvas()->GetLayer(0);
    for (int y = 300; y < 500; ++y) {
        for (int x = 300; x < 700; ++x) {
            layer.Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x / 3), 120, 200, static_cast<uint8_t>(y / 2)));   // meio transparente
        }
    }
    canvas.RecompositeAll();
    const auto drawing = TestHash::HashCanvasPixels(*canvas.GetCanvas());
    main.ToggleReferenceWindow();
    QApplication::processEvents();
    reference_window& window = *main.GetReferenceWindow();
    QTemporaryDir dir;
    const QString file = dir.filePath("Olhos azuis.png");
    assert(TwoHalves(200, 100).save(file));
    window.SetImage(ReferenceWindowIo::LoadImageFile(file));
    assert(window.Board().At(0).name == "Olhos azuis");   // nasce com o nome do arquivo
    window.SelectImage(-1);
    desk.Put(window.Board().At(0));
    canvas.SetZoom(1);
    desk.Select(-1);

    auto& tones = static_cast<QAbstractButton&>(Child(window, "btnTones"));
    auto* action = main.findChild<QAction*>("actionVerTons");
    assert(tones.isVisible() && action && !action->isChecked());
    const auto painted = [&]() {   // um pedaço da tinta que não está debaixo de nada
        return QRectF(canvas.CanvasToScreen(Vec2(420, 320), Vec2(canvas.width() * 0.5, canvas.height() * 0.5)).x,
                      canvas.CanvasToScreen(Vec2(420, 320), Vec2(canvas.width() * 0.5, canvas.height() * 0.5)).y, 100, 100).toRect();
    };
    canvas.SetPan(450, 400);
    assert(!OnlyTones(canvas.grab().toImage(), painted()));
    tones.click();
    assert(canvas.IsTonesView() && action->isChecked());
    assert(OnlyTones(canvas.grab().toImage(), painted()));
    const QRect card = desk.Card(0)->geometry();
    assert(OnlyTones(desk.Card(0)->grab().toImage(), QRect(10, 10, card.width() - 20, card.height() - 20)));
    const QPoint on_board = window.ViewPointOf(window.Board().At(0).center).toPoint();
    assert(OnlyTones(Child(window, "imageView").grab().toImage(), QRect(on_board - QPoint(20, 10), QSize(40, 20))));
    action->trigger();
    assert(!canvas.IsTonesView() && !tones.isChecked());
    assert(TestHash::HashCanvasPixels(*canvas.GetCanvas()) == drawing);

    std::cout << "[14] a etiqueta com o nome, o Detalhe com o controle e a barrinha no canvas estreito" << std::endl;
    desk.Select(0);
    desk.Act(ReferenceAction::Link);
    QWidget& label = Child(canvas, "referenceLinkMove");
    const ReferenceItem& linked = desk.Board().At(0);
    const Vec2 corner = canvas.CanvasToScreen(Vec2(linked.link.x(), linked.link.y()), Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
    assert(label.isVisible() && std::abs(label.x() - corner.x) <= 1 && std::abs(label.geometry().bottom() + 1 - corner.y) <= 1);
    assert(label.width() > label.fontMetrics().horizontalAdvance("Olhos azuis"));
    auto* link = static_cast<QToolButton*>(desk.Bar().Button(ReferenceAction::Link));
    assert(link->toolButtonStyle() == Qt::ToolButtonTextBesideIcon && link->width() > link->height());
    emit desk.detailWanted(true);
    auto* slider = window.Detail()->findChild<QSlider*>("detailZoom");
    assert(slider && slider->value() == 30);
    slider->setValue(80);
    assert(Near(window.Detail()->View().Zoom(), 8));
    window.Detail()->View().SetZoom(5);
    assert(slider->value() == 50);
    desk.LookAtAll();
    const QRect sheet = QRect(canvas.CanvasToScreen(Vec2(0, 0), Vec2(canvas.width() * 0.5, canvas.height() * 0.5)).x, 0, 1, 1);
    assert(canvas.rect().contains(sheet.topLeft()) && canvas.rect().contains(desk.Card(0)->geometry()));
    desk.Bar().PlaceNear(QRectF(10, 60, 50, 50), QRect(0, 0, 460, 300));
    assert(desk.Bar().width() <= 460 && link->toolButtonStyle() == Qt::ToolButtonIconOnly);
    desk.Bar().PlaceNear(QRectF(10, 60, 50, 50), QRect(0, 0, 1400, 300));
    assert(link->toolButtonStyle() == Qt::ToolButtonTextBesideIcon);
}

void TestDeskOnDisk() {
    std::cout << "[11] cada documento tem a sua mesa, e ela volta com o arquivo" << std::endl;
    QTemporaryDir dir;
    StartMain main;
    CanvasWidget& canvas = *main.GetCanvasWidget();
    const auto files = [&]() {
        BackgroundSave::Shared().Wait();
        return QDir(dir.path()).entryList(QDir::Files).size();
    };
    const auto one = std::make_shared<Canvas>(300, 200, 96);
    const auto two = std::make_shared<Canvas>(300, 200, 96);
    ReferenceBoard source;
    (void)source.Add(TwoHalves(40, 20), QPointF());
    {
        ReferenceDesk desk(canvas, dir.path());
        desk.Open(one, "");
        desk.Put(source.At(0));
        desk.Open(two, "");
        assert(desk.Board().Count() == 0 && files() == 0);   // sem arquivo, nada no disco
        desk.Open(one, "");
        assert(desk.Board().Count() == 1);
        desk.Open(one, "/tmp/um.draw");   // salvo agora: leva a mesa
        assert(files() == 2);
        desk.Select(0);
        desk.Act(ReferenceAction::Remove);
        desk.Undo();
        desk.Select(0);
        desk.Act(ReferenceAction::Mirror);
    }
    {
        ReferenceDesk desk(canvas, dir.path());
        desk.Open(two, "/tmp/outro.draw");
        assert(desk.Board().Count() == 0);
        desk.Open(one, "/tmp/um.draw");
        assert(desk.Board().Count() == 1 && desk.Board().At(0).mirrored);
        desk.Select(0);
        desk.Act(ReferenceAction::Remove);
    }
    assert(files() == 0);
}

// Não confere nada: grava as telas para olhar.
void Shoot() {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (folder.isEmpty()) {
        return;
    }
    StartMain main;
    main.resize(1600, 950);
    main.show();
    QApplication::processEvents();
    assert(Zones::InstallInterface(main, "essencial"));
    QApplication::processEvents();
    CanvasWidget& canvas = *main.GetCanvasWidget();
    ReferenceDesk& desk = *main.GetReferenceDesk();
    main.ToggleReferenceWindow();
    reference_window& window = *main.GetReferenceWindow();
    window.SetImage(QImage());
    QList<QImage> images;
    for (const QString& file : QDir(folder).entryList({"*.webp"}, QDir::Files)) {
        images.append(ReferenceWindowIo::LoadImageFile(QDir(folder).filePath(file)));
    }
    if (images.isEmpty()) {
        images = {TwoHalves(400, 300), TwoHalves(300, 400), TwoHalves(500, 260)};
    }
    window.AddImages(images);
    window.ArrangeImages();
    window.SelectImage(0);
    const auto shoot = [&](const char* name) {
        QApplication::processEvents();
        QApplication::processEvents();
        main.grab().save(QDir(folder).filePath(QStringLiteral("mesa_%1.png").arg(name)));
    };
    canvas.ZoomReset();
    canvas.SetZoom(0.4F);
    shoot("quadro");
    desk.Put(window.Board().At(0));
    desk.Put(window.Board().At(1));
    DragCard(canvas, *desk.Card(1), desk.Card(1)->Item().center, QPointF(150, 200));
    desk.Act(ReferenceAction::Link);
    desk.Act(ReferenceAction::Overlay);
    desk.Act(ReferenceAction::Grid);
    window.Act(ReferenceAction::Gray);
    shoot("ligada");
    emit desk.detailWanted(true);
    emit canvas.cursorMoved(static_cast<int>(desk.Board().At(1).link.center().x()), static_cast<int>(desk.Board().At(1).link.center().y()), 0);
    QElapsedTimer wait;
    wait.start();
    while (wait.elapsed() < 80) QApplication::processEvents();
    shoot("detalhe");
    canvas.SetTonesView(true);
    shoot("tons");
    canvas.SetTonesView(false);
    desk.Act(ReferenceAction::Pin);
    assert(Zones::SwitchLightDark());
    shoot("claro");
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    TestItem();
    TestBoardEdits();
    TestDesk();
    TestDeskOnDisk();
    TestButtonsWithNothing();
    TestTonesAndNames();
    TestUnsavedGoesBack();
    TestNoteStaysPut();
    Shoot();
    std::cout << "[PASS] ReferenceDeskUi" << std::endl;
    return 0;
}
