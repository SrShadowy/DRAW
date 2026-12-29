// F51b — clique com o botão direito no canvas abre o menu em semicírculo: espelhar/girar a vista (a
// arte e o desfazer não mudam, e a barra mostra como voltar) e trocar entre ferramenta e borracha. Com DRAW_TEST_SHOTS=<pasta>, grava uma imagem de cada posição.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/common/radial_menu.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "app_font.hpp"
#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QTemporaryDir>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 860;
constexpr int kEdgeDistancePx = 20;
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

// A parte da janela que está na tela (a tela do modo offscreen é menor que a janela do teste).
QRect VisibleArea(const StartMain& window) {
    return window.geometry().intersected(window.screen()->availableGeometry());
}

// Ponto do canvas com espaço à direita para o menu inteiro.
QPoint RoomyPoint(const CanvasWidget& widget, const StartMain& window) {
    const QRect canvas(widget.mapToGlobal(QPoint(0, 0)), widget.size());
    const QRect visible = canvas.intersected(VisibleArea(window));
    return widget.mapFromGlobal(QPoint(visible.left() + kEdgeDistancePx, visible.center().y()));
}

RadialMenu* OpenMenu(CanvasWidget& widget, const QPoint& pos) {
    RightClick(widget, pos);
    QApplication::processEvents();
    return qobject_cast<RadialMenu*>(QApplication::activePopupWidget());
}

int SliceNamed(const RadialMenu& menu, const QString& text) {
    const QList<QAction*> actions = menu.actions();
    for (int i = 0; i < actions.size(); ++i) {
        if (actions[i]->text() == text) {
            return i;
        }
    }
    return RadialMenu::kNoSlice;
}

void ClickMenu(RadialMenu& menu, const QPointF& pos) {
    for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type, pos, menu.mapToGlobal(pos), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&menu, &event);
    }
    QApplication::processEvents();
}

void PressKey(RadialMenu& menu, int key) {
    QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(&menu, &event);
}

void SaveShot(RadialMenu& menu, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (folder.isEmpty()) {
        return;
    }
    QMouseEvent hover(QEvent::MouseMove, menu.SliceCenter(2), menu.mapToGlobal(menu.SliceCenter(2)),
                      Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&menu, &hover);
    menu.grab().save(QString("%1/radial_%2.png").arg(folder, name));
    QEvent leave(QEvent::Leave);   // a foto não deixa fatia marcada
    QApplication::sendEvent(&menu, &leave);
}

void Pick(CanvasWidget& widget, const QPoint& pos, const QString& text) {
    RadialMenu* menu = OpenMenu(widget, pos);
    assert(menu && "o clique direito não abriu o menu de contexto");
    const int slice = SliceNamed(*menu, text);
    assert(slice != RadialMenu::kNoSlice);
    ClickMenu(*menu, menu->SliceCenter(slice));
    assert(!QApplication::activePopupWidget());
}

bool SamePoint(Vec2 a, Vec2 b) {
    return std::abs(a.x - b.x) < 0.01 && std::abs(a.y - b.y) < 0.01;
}

void TestTheMenuTurnsTheView() {
    std::cout << "[1] O menu gira e espelha a vista, a arte não muda e a barra acompanha" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    auto canvas = window.ActiveCanvas();
    CanvasWidget* widget = window.GetCanvasWidget();
    assert(canvas && widget);
    const int32_t w = canvas->Width();
    const int32_t h = canvas->Height();
    canvas->ActiveLayer()->Grid().SetPixel(3, 5, kRed);
    canvas->ActiveLayer()->BumpRevision();
    const size_t undo_before = widget->History().UndoSteps();
    auto* angle_reset = window.findChild<QPushButton*>("btnRotateReset");
    auto* flip = window.findChild<QPushButton*>("btnViewFlip");
    assert(angle_reset && !angle_reset->isChecked() && flip && !flip->isChecked());

    const QPoint click = RoomyPoint(*widget, window);
    RadialMenu* menu = OpenMenu(*widget, click);
    assert(menu && menu->FacingDegrees() == 0);
    SaveShot(*menu, "janela");
    PressKey(*menu, Qt::Key_Escape);
    QApplication::processEvents();

    const QPointF center(click);
    const auto at = [&](double dx, double dy) { return widget->MapScreenToCanvas(center + QPointF(dx, dy)); };
    const Vec2 pivot = at(0, 0);
    const Vec2 start_right = at(40, 0);

    Pick(*widget, click, "Girar a Vista 90° Horário");
    assert(SamePoint(at(0, 0), pivot));           // gira em volta do clique
    assert(SamePoint(at(0, 40), start_right));    // o que estava à direita foi para baixo
    assert(angle_reset->isChecked() && !flip->isChecked());

    // Com a vista girada, espelhar é o que se vê na tela: troca a esquerda com a direita dela.
    const Vec2 right = at(40, 15);
    Pick(*widget, click, "Espelhar a Vista na Horizontal");
    assert(SamePoint(at(-40, 15), right));
    assert(flip->isChecked());
    Pick(*widget, click, "Espelhar a Vista na Vertical");
    assert(SamePoint(at(-40, -15), right));
    assert(!flip->isChecked());                   // os dois espelhos juntos são meia volta
    Pick(*widget, click, "Girar a Vista 180°");
    assert(SamePoint(at(40, 15), right));
    Pick(*widget, click, "Girar a Vista 90° Anti-horário");
    assert(SamePoint(at(40, 0), start_right));
    assert(!angle_reset->isChecked());

    // A volta: pela fatia, e pelos botões acesos da barra.
    Pick(*widget, click, "Girar a Vista 180°");
    Pick(*widget, click, "Espelhar a Vista na Horizontal");
    assert(angle_reset->isChecked() && flip->isChecked());
    if (const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS"); !folder.isEmpty()) {
        flip->parentWidget()->grab().save(folder + "/barra_girada.png");
    }
    Pick(*widget, click, "Voltar a Vista ao Normal");
    assert(SamePoint(at(40, 0), start_right));
    assert(!angle_reset->isChecked() && !flip->isChecked());
    Pick(*widget, click, "Girar a Vista 90° Horário");
    angle_reset->click();
    assert(!angle_reset->isChecked());
    angle_reset->click();
    assert(!angle_reset->isChecked());   // já endireitada: o clique não acende o botão
    flip->click();
    assert(flip->isChecked() && widget->IsHorizontalFlipped());
    flip->click();
    assert(!flip->isChecked() && !widget->IsHorizontalFlipped());

    // Com a vista girada, o botão Espelho desfaz o espelho feito pelo menu.
    Pick(*widget, click, "Girar a Vista 90° Horário");
    const double turned = widget->ViewportRotation();
    Pick(*widget, click, "Espelhar a Vista na Horizontal");
    flip->click();
    assert(!flip->isChecked() && std::abs(widget->ViewportRotation() - turned) < 1e-6);
    angle_reset->click();

    // O item do menu Visualização diz 90° e gira 90°.
    const Vec2 before = widget->MapScreenToCanvas(widget->ViewAnchor());
    for (int i = 0; i < 4; ++i) {
        window.findChild<QAction*>("actionGirar90Horario")->trigger();
        assert(angle_reset->isChecked() == (i < 3));
    }
    assert(SamePoint(widget->MapScreenToCanvas(widget->ViewAnchor()), before));

    assert(canvas->ActiveLayer()->Grid().GetPixel(3, 5) == kRed);
    assert(canvas->Width() == w && canvas->Height() == h);
    assert(widget->History().UndoSteps() == undo_before);
}

void TestSlicesEdgesAndCancel() {
    std::cout << "[2] Escolha pela direção, teclado e fechar sem escolher" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    CanvasWidget* widget = window.GetCanvasWidget();
    const size_t undo_before = widget->History().UndoSteps();
    const QPoint middle = RoomyPoint(*widget, window);

    RadialMenu* menu = OpenMenu(*widget, middle);
    assert(menu);
    const QPointF center = menu->mapFromGlobal(QPointF(widget->mapToGlobal(middle)));
    for (int i = 0; i < menu->actions().size(); ++i) {
        const QPointF slice = menu->SliceCenter(i);
        assert(menu->SliceAt(slice) == i);
        assert(menu->SliceAt(center + (slice - center) * 1.8) == i);   // passou do arco, mesma direção
    }
    assert(menu->SliceAt(center) == RadialMenu::kNoSlice);
    assert(menu->SliceAt(center - QPointF(60, 0)) == RadialMenu::kNoSlice);
    ClickMenu(*menu, center);
    assert(!QApplication::activePopupWidget());

    // Clicar longe só fecha: o clique não é repassado ao canvas, que pintaria.
    menu = OpenMenu(*widget, middle);
    const QPointF far_away(-kEdgeDistancePx, -kEdgeDistancePx);
    QMouseEvent outside(QEvent::MouseButtonPress, far_away, menu->mapToGlobal(far_away), Qt::LeftButton,
                        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(menu, &outside);
    assert(menu->testAttribute(Qt::WA_NoMouseReplay));
    QApplication::processEvents();
    assert(!QApplication::activePopupWidget());

    // Soltar sem ter apertado aqui (o botão que abriu o menu) não escolhe.
    menu = OpenMenu(*widget, middle);
    QMouseEvent stray(QEvent::MouseButtonRelease, menu->SliceCenter(0), menu->mapToGlobal(menu->SliceCenter(0)),
                      Qt::RightButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(menu, &stray);
    assert(QApplication::activePopupWidget() == menu);
    PressKey(*menu, Qt::Key_Escape);
    QApplication::processEvents();
    assert(!QApplication::activePopupWidget());
    assert(widget->History().UndoSteps() == undo_before);

    menu = OpenMenu(*widget, middle);
    // Pelo teclado: a primeira fatia gira a vista.
    PressKey(*menu, Qt::Key_Down);
    PressKey(*menu, Qt::Key_Return);
    QApplication::processEvents();
    assert(window.findChild<QPushButton*>("btnRotateReset")->isChecked());
}

// O canvas no meio da janela, com painel dos dois lados, em cima e embaixo: o arco vira para onde há
// canvas, com o centro no cursor. Só bem no canto o centro se afasta, e o arco abre na diagonal.
void TestTurnsToWhereThereIsCanvas() {
    std::cout << "[3] O arco vira conforme o lugar do canvas, sem cobrir os painéis" << std::endl;
    constexpr int kArcPx = 104;
    QWidget window;
    window.setGeometry(0, 0, 790, 760);
    QWidget canvas(&window);
    canvas.setGeometry(100, 100, 600, 560);
    window.show();
    QApplication::processEvents();
    const QRect area(canvas.mapToGlobal(QPoint(0, 0)), canvas.size());
    const int near = kEdgeDistancePx;
    const struct {
        const char* name;
        QPoint at;
        int facing;
        bool center_on_cursor;
    } cases[] = {
        {"direita", QPoint(area.left() + near, area.center().y()), 0, true},
        {"esquerda", QPoint(area.right() - near, area.center().y()), 180, true},
        {"cima", QPoint(area.center().x(), area.bottom() - near), 270, true},
        {"baixo", QPoint(area.center().x(), area.top() + near), 90, true},
        {"canto_cima_esquerda", area.topLeft() + QPoint(near, near), 45, false},
        {"canto_cima_direita", area.topRight() + QPoint(-near, near), 135, false},
        {"canto_baixo_direita", area.bottomRight() - QPoint(near, near), 225, false},
        {"canto_baixo_esquerda", area.bottomLeft() + QPoint(near, -near), 315, false},
    };
    for (const auto& test : cases) {
        auto* menu = new RadialMenu(&canvas);
        for (const char* text : {"Primeira opção", "Segunda opção", "Terceira opção", "Quarta opção", "Quinta opção"}) {
            menu->addAction(new QAction(text, menu));
        }
        menu->Popup(test.at);
        std::cout << "  " << test.name << ": " << menu->FacingDegrees() << std::endl;
        assert(menu->FacingDegrees() == test.facing);
        const QPointF center = menu->mapToGlobal(menu->Center());
        assert((QLineF(center, test.at).length() < 1.0) == test.center_on_cursor);
        for (int i = 0; i < menu->actions().size(); ++i) {
            const QPointF slice = menu->SliceCenter(i);
            assert(menu->SliceAt(slice) == i);
            const QPointF direction = slice - menu->Center();
            const QPointF edge = center + direction * (kArcPx / std::hypot(direction.x(), direction.y()));
            assert(QRectF(area).contains(edge));   // o arco inteiro no canvas
            assert(menu->SliceAt(menu->Center() - direction) == RadialMenu::kNoSlice);
        }
        SaveShot(*menu, test.name);
        menu->close();
        QApplication::processEvents();
    }
}

void TestEraserToggle() {
    std::cout << "[4] A fatia da borracha vai e volta para a ferramenta de antes" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    CanvasWidget* widget = window.GetCanvasWidget();
    auto* panel = window.GetToolPanelWidget();
    panel->SelectTool(ToolId::Marker);
    const QPoint middle = RoomyPoint(*widget, window);

    RadialMenu* menu = OpenMenu(*widget, middle);
    assert(menu && SliceNamed(*menu, "Voltar da Borracha") == RadialMenu::kNoSlice);
    ClickMenu(*menu, menu->SliceCenter(SliceNamed(*menu, "Trocar para a Borracha")));
    assert(panel->CurrentToolId() == ToolId::Eraser && panel->ToolBeforeEraser() == ToolId::Marker);

    menu = OpenMenu(*widget, middle);
    assert(menu && SliceNamed(*menu, "Trocar para a Borracha") == RadialMenu::kNoSlice);
    ClickMenu(*menu, menu->SliceCenter(SliceNamed(*menu, "Voltar da Borracha")));
    assert(panel->CurrentToolId() == ToolId::Marker);
}

void TestDragAndLeftClickDoNotOpenTheMenu() {
    std::cout << "[5] Arrastar com o direito e clicar com o esquerdo não abrem o menu" << std::endl;
    StartMain window;
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    QApplication::processEvents();
    CanvasWidget* widget = window.GetCanvasWidget();
    assert(widget);
    // A janela liga o sinal ao menu; aqui interessa só quando o sinal sai.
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
    DrawTest::UseAppFont();   // o lado do arco depende da largura dos nomes
    TestTheMenuTurnsTheView();
    TestSlicesEdgesAndCancel();
    TestTurnsToWhereThereIsCanvas();
    TestEraserToggle();
    TestDragAndLeftClickDoNotOpenTheMenu();
    std::cout << "CanvasContextMenu: todos os testes passaram." << std::endl;
    return 0;
}
