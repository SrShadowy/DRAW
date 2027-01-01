// F41c/F41d — régua reta e guias de perspectiva de 1, 2 e 3 pontos. Aqui: o modelo puro (direções,
// encaixe, decisão da direção, posição de fábrica dos pontos de fuga) e, na StartMain real por
// eventos de mouse, que a ferramenta Régua desenha e ajusta a guia sem tocar documento nem
// histórico, que o traço encaixado é igual, pixel a pixel, ao traço reto feito à mão, que guia
// desligada não muda nada, que a perspectiva prende o traço à linha de fuga e que a régua livre põe
// o traço em cima dela e se move pelo corpo.
#include "../src/tools/stroke_guide.hpp"
#include "../src/ui/canvas/canvas_guide_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/shortcuts/shortcut_actions.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QStandardPaths>
#include <cassert>
#include <cmath>
#include <initializer_list>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 900;
constexpr int kTestWindowHeight = 700;
constexpr double kEps = 1e-9;
constexpr double kDecideDistance = 6.0;
constexpr int32_t kSheetWidth = 800;
constexpr int32_t kSheetHeight = 600;

double Cross(Vec2 a, Vec2 b) {
    return a.x * b.y - a.y * b.x;
}

// `p` está sobre a reta que passa por `a` e `b`.
bool OnLine(Vec2 p, Vec2 a, Vec2 b) {
    constexpr double kLineEps = 1e-6;
    return std::abs(Cross(p - a, b - a)) / (b - a).Length() < kLineEps;
}

// Teste 1 — modelo puro: régua reta (paralelas, nos dois sentidos), ângulo com Shift, e a
// perspectiva: direções de cada tipo, espera até decidir, direção travada até o fim do traço.
void TestModel() {
    std::cout << "[1] modelo: regua, angulo, direcoes e decisao da perspectiva..." << std::endl;
    StrokeGuide off;
    assert(!off.Snaps() && DirectionsFrom(off, Vec2(5, 5)).count == 0);
    GuideSnap idle;
    idle.Begin(off, Vec2(5, 5), kDecideDistance);
    assert(!idle.Active());
    const Vec2 raw(40, 70);
    const Vec2 untouched = idle.Apply(raw);
    assert(untouched.x == raw.x && untouched.y == raw.y);

    // Régua horizontal desenhada em outro lugar: o traço corre paralelo a ela, de onde começou.
    StrokeGuide ruler;
    ruler.kind = GuideKind::Ruler;
    assert(!ruler.Snaps());   // sem régua desenhada
    ruler.rulers.push_back({.kind = ruler.kind});
    ruler.rulers[0].a = Vec2(10, 10);
    ruler.rulers[0].b = Vec2(110, 10);
    GuideSnap snap;
    snap.Begin(ruler, Vec2(50, 80), kDecideDistance);
    assert(snap.Active());
    Vec2 p = snap.Apply(Vec2(90, 95));
    assert(p.x == 90 && p.y == 80);
    p = snap.Apply(Vec2(20, 60));   // para trás também
    assert(p.x == 20 && p.y == 80);
    snap.End();
    assert(!snap.Active());

    ruler.rulers[0].b = Vec2(110, 110);   // 45 graus
    snap.Begin(ruler, Vec2(0, 0), kDecideDistance);
    p = snap.Apply(Vec2(30, 10));
    assert(std::abs(p.x - 20) < kEps && std::abs(p.y - 20) < kEps);

    const Vec2 stepped = SnapRulerAngle(Vec2(0, 0), Vec2(100, 10), kRulerAngleStepDeg);
    assert(std::abs(stepped.y) < kEps && std::abs(stepped.x - Vec2(100, 10).Length()) < kEps);

    // Um ponto de fuga: linha de fuga, horizontal ou vertical, conforme o movimento.
    StrokeGuide one;
    one.kind = GuideKind::Perspective1;
    assert(!one.Snaps());   // pontos de fuga ainda não posicionados
    PlaceDefaultVanishingPoints(one, GuideKind::Perspective1, kSheetWidth, kSheetHeight);
    assert(one.Snaps() && one.vanishing[0].x == kSheetWidth / 2 && one.vanishing[0].y == kSheetHeight / 2);
    const Vec2 vp = one.vanishing[0];
    const Vec2 start(vp.x - 100, vp.y - 100);
    assert(DirectionsFrom(one, start).count == 3);
    assert(DirectionsFrom(one, vp).count == 2);   // em cima do ponto de fuga não há linha de fuga

    snap.Begin(one, start, kDecideDistance);
    p = snap.Apply(Vec2(start.x + 2, start.y + 2));   // ainda não andou o bastante: espera
    assert(p.x == start.x && p.y == start.y);
    p = snap.Apply(Vec2(start.x + 30, start.y + 32));
    assert(OnLine(p, start, vp) && p.x > start.x + 20);
    p = snap.Apply(Vec2(start.x + 5, start.y + 90));   // a direção não muda mais neste traço
    assert(OnLine(p, start, vp));

    snap.Begin(one, start, kDecideDistance);
    p = snap.Apply(Vec2(start.x + 40, start.y + 3));
    assert(p.y == start.y && p.x == start.x + 40);   // horizontal
    snap.Begin(one, start, kDecideDistance);
    p = snap.Apply(Vec2(start.x - 2, start.y + 50));
    assert(p.x == start.x && p.y == start.y + 50);   // vertical

    // Dois pontos: duas linhas de fuga e a perpendicular ao horizonte (vertical, se ele é horizontal).
    StrokeGuide two;
    PlaceDefaultVanishingPoints(two, GuideKind::Perspective2, kSheetWidth, kSheetHeight);
    two.kind = GuideKind::Perspective2;
    assert(two.vanishing[0].x < 0 && two.vanishing[1].x > kSheetWidth);
    assert(two.vanishing[0].y == two.vanishing[1].y);
    const Vec2 mid(400, 200);
    snap.Begin(two, mid, kDecideDistance);
    p = snap.Apply(Vec2(mid.x + 3, mid.y + 60));
    assert(std::abs(p.x - mid.x) < kEps && std::abs(p.y - (mid.y + 60)) < kEps);
    snap.Begin(two, mid, kDecideDistance);
    p = snap.Apply(Vec2(mid.x + 60, mid.y + 12));
    assert(OnLine(p, mid, two.vanishing[1]));
    // Horizonte inclinado: a "vertical" acompanha.
    two.vanishing[0] = Vec2(0, 0);
    two.vanishing[1] = Vec2(100, 100);
    snap.Begin(two, Vec2(300, 100), kDecideDistance);
    p = snap.Apply(Vec2(270, 131));
    const Vec2 run = p - Vec2(300, 100);
    assert(std::abs(run.x + run.y) < kEps && run.Length() > 30);   // ao longo de (-1, 1)

    // Três pontos: só as três linhas de fuga. Trocar de tipo sem reposicionar não encaixa.
    StrokeGuide three;
    PlaceDefaultVanishingPoints(three, GuideKind::Perspective3, kSheetWidth, kSheetHeight);
    three.kind = GuideKind::Perspective3;
    assert(three.vanishing[2].y < 0 && DirectionsFrom(three, mid).count == 3);
    snap.Begin(three, mid, kDecideDistance);
    p = snap.Apply(Vec2(mid.x + 1, mid.y - 70));
    assert(OnLine(p, mid, three.vanishing[2]));
    three.kind = GuideKind::Perspective1;
    assert(!three.Snaps());

    // Régua livre: o traço corre SOBRE a régua, onde quer que comece.
    StrokeGuide on_line;
    on_line.kind = GuideKind::RulerOnLine;
    on_line.rulers.push_back({.kind = on_line.kind});
    on_line.rulers[0].a = Vec2(10, 10);
    on_line.rulers[0].b = Vec2(110, 10);
    snap.Begin(on_line, Vec2(50, 80), kDecideDistance);
    assert(snap.Active() && snap.Origin().x == 50 && snap.Origin().y == 10);
    p = snap.Apply(Vec2(90, 95));
    assert(p.x == 90 && p.y == 10);

    assert(ToolOfShortcutAction(ShortcutAction::ToolRuler) == ToolId::Ruler);
    assert(ShortcutActionFromKey("paint.toggle_guide") == ShortcutAction::ToggleGuide);
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    ToolPanelWidget& panel;
    QPoint center;
    BrushParams pen;   // a caneta com que a janela abriu

    Window() : canvas(*InitWindow(main).GetCanvasWidget()), panel(*main.GetToolPanelWidget()) {
        canvas.ZoomReset();   // 100%, sem giro: px de tela e de canvas diferem só por um deslocamento
        QApplication::processEvents();
        center = canvas.rect().center();
        pen = main.GetBrushEngine().Params();
    }

    ~Window() {
        Select(ToolId::Pen);   // a ferramenta ativa é lembrada entre execuções
        main.SettingsStore().ResetToDefaults();
    }

    static StartMain& InitWindow(StartMain& window) {
        window.SettingsStore().ResetToDefaults();
        window.resize(kTestWindowWidth, kTestWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();
        window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        QApplication::processEvents();
        return window;
    }

    // Escolher a ferramenta recarrega os parâmetros gravados, que outro teste rodando ao mesmo
    // tempo pode ter mudado: a caneta volta a ser sempre a mesma, direto no motor, para os traços
    // comparados por hash serem feitos com o mesmo pincel.
    void Select(ToolId id) {
        panel.SelectTool(id);
        QApplication::processEvents();
        if (id == ToolId::Pen) {
            main.GetBrushEngine().SetParams(pen);
        }
    }

    void Mouse(QEvent::Type type, QPoint at) {
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, QPointF(at), QPointF(at), Qt::LeftButton, held, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &ev);
    }

    // Aperta no primeiro ponto, passa pelos do meio e solta no último (px de tela do canvas).
    void Drag(std::initializer_list<QPoint> path) {
        size_t i = 0;
        for (const QPoint& at : path) {
            if (i == 0) {
                Mouse(QEvent::MouseButtonPress, at);
            } else {
                Mouse(QEvent::MouseMove, at);
            }
            if (i + 1 == path.size()) {
                Mouse(QEvent::MouseButtonRelease, at);
            }
            ++i;
        }
        QApplication::processEvents();
    }

    // Como o teclado de verdade: o evento do próprio Shift traz o estado de ANTES da tecla
    // (QKeyEvent::modifiers() inverte o bit para devolver o de depois).
    void Shift(bool down) {
        QKeyEvent ev(down ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_Shift,
                     down ? Qt::NoModifier : Qt::ShiftModifier);
        QApplication::sendEvent(&canvas, &ev);
    }

    void ChooseGuide(GuideKind kind) {
        QComboBox* combo = panel.GuideKindCombo();
        const int index = combo->findData(static_cast<int>(kind));
        assert(index >= 0);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
        QApplication::processEvents();
    }

    [[nodiscard]] Vec2 ToCanvas(QPoint screen) const { return canvas.MapScreenToCanvas(screen); }
    [[nodiscard]] QPoint ToScreen(Vec2 c) const {
        const Vec2 s = canvas.CanvasToScreen(c, Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
        return QPoint(static_cast<int>(std::lround(s.x)), static_cast<int>(std::lround(s.y)));
    }
    [[nodiscard]] const StrokeGuide& Guide() const { return CanvasGuideHandler::Guide(canvas); }
    [[nodiscard]] GuideKind PanelKind() const {
        return static_cast<GuideKind>(panel.GuideKindCombo()->currentData().toInt());
    }
    [[nodiscard]] size_t UndoSteps() { return canvas.History().UndoSteps(); }
    uint64_t Hash() { return TestHash::HashCanvasPixels(*canvas.GetCanvas()); }
};

bool SamePoint(Vec2 a, Vec2 b) {
    return std::abs(a.x - b.x) < kEps && std::abs(a.y - b.y) < kEps;
}

// Teste 2 — a ferramenta Régua: clique sozinho não faz nada, arrastar desenha a régua e liga a
// guia (o painel acompanha), a alça ajusta, Shift prende o ângulo. Documento e histórico intactos.
void TestRulerTool() {
    std::cout << "[2] ferramenta Regua: desenhar, ajustar e Shift; sem tocar o documento..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const size_t steps = w.UndoSteps();
    assert(w.Guide().kind == GuideKind::Off && w.PanelKind() == GuideKind::Off);
    assert(w.panel.GuideKindCombo()->parentWidget()->isHidden());   // seção só com a Régua

    w.Select(ToolId::Ruler);
    assert(w.canvas.ActiveToolId() == ToolId::Ruler);
    assert(!w.panel.GuideKindCombo()->parentWidget()->isHidden());
    for (size_t kind = 0; kind < kGuideKindCount; ++kind) {
        assert(w.panel.GuideKindCombo()->findData(static_cast<int>(kind)) >= 0);   // todos no painel
    }

    const QPoint a = w.center + QPoint(-120, -40);
    const QPoint b = w.center + QPoint(90, 30);
    w.Drag({a});   // clique sem arrastar
    assert(w.Guide().kind == GuideKind::Off && !w.Guide().Selected());

    w.Drag({a, w.center, b});
    assert(w.Guide().kind == GuideKind::Ruler && w.Guide().Selected() && w.Guide().Snaps());
    assert(SamePoint(w.Guide().Selected()->a, w.ToCanvas(a)) && SamePoint(w.Guide().Selected()->b, w.ToCanvas(b)));
    assert(w.PanelKind() == GuideKind::Ruler);   // o painel acompanha o canvas

    const QPoint b2 = w.center + QPoint(100, -90);
    w.Drag({b, b2});   // pela alça: só a ponta B muda
    assert(SamePoint(w.Guide().Selected()->a, w.ToCanvas(a)) && SamePoint(w.Guide().Selected()->b, w.ToCanvas(b2)));

    w.Shift(true);
    w.Drag({w.center + QPoint(-200, 100), w.center + QPoint(-90, 112)});   // régua nova, quase horizontal
    w.Shift(false);
    const Vec2 run = w.Guide().Selected()->b - w.Guide().Selected()->a;
    const double steps_of_angle = RadToDeg(std::atan2(run.y, run.x)) / kRulerAngleStepDeg;
    assert(std::abs(steps_of_angle - std::round(steps_of_angle)) < kEps);
    assert(std::abs(run.y) < kEps);   // o múltiplo de 15 graus mais próximo é a horizontal

    assert(w.Hash() == blank && w.UndoSteps() == steps);   // nada pintado, nada no histórico
}

// Teste 3 — o traço com a régua: os mesmos pixels do traço reto feito à mão; guia desligada = o
// traço de sempre; um traço = um passo de desfazer.
void TestStrokeFollowsRuler() {
    std::cout << "[3] traco encaixado = traco reto; guia desligada nao muda nada..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();

    const QPoint start = w.center + QPoint(-60, 10);
    const std::initializer_list<QPoint> wobbly = {start, w.center + QPoint(-30, 25), w.center + QPoint(0, -5),
                                                  w.center + QPoint(50, 30)};
    const std::initializer_list<QPoint> straight = {start, w.center + QPoint(-30, 10),
                                                    w.center + QPoint(0, 10), w.center + QPoint(50, 10)};

    w.Drag(wobbly);
    const uint64_t free_hand = w.Hash();
    assert(free_hand != blank);
    w.canvas.Undo();
    w.Drag(straight);
    const uint64_t by_hand = w.Hash();
    assert(by_hand != blank && by_hand != free_hand);
    w.canvas.Undo();
    assert(w.Hash() == blank);

    // Régua horizontal, desenhada longe do traço: vale a direção, não a posição.
    w.Select(ToolId::Ruler);
    w.Drag({w.center + QPoint(-80, -120), w.center + QPoint(80, -120)});
    assert(w.Guide().Snaps());
    w.Select(ToolId::Pen);

    const size_t steps = w.UndoSteps();
    w.Drag(wobbly);
    assert(w.Hash() == by_hand);            // o traço torto saiu reto, igual ao feito à mão
    assert(w.UndoSteps() == steps + 1);     // um traço, um passo
    w.canvas.Undo();
    assert(w.Hash() == blank);

    // Desligar pelo atalho: o traço volta a ser o de sempre; religar devolve a mesma régua.
    CanvasGuideHandler::Toggle(w.canvas);
    assert(w.Guide().kind == GuideKind::Off && w.PanelKind() == GuideKind::Off);
    w.Drag(wobbly);
    assert(w.Hash() == free_hand);
    w.canvas.Undo();
    CanvasGuideHandler::Toggle(w.canvas);
    assert(w.Guide().kind == GuideKind::Ruler && w.Guide().Snaps() && w.PanelKind() == GuideKind::Ruler);
    w.Drag(wobbly);
    assert(w.Hash() == by_hand);
    w.canvas.Undo();
}

// Maior distância (px de canvas) de um pixel pintado da camada ativa até a reta por `a` e `b`, e
// quantos pixels foram pintados.
struct LineSpread {
    double max_distance = 0;
    size_t painted = 0;
    double max_along = 0;   // o mais longe que a tinta chegou, de `a` na direção de `b`
};

LineSpread MeasureAgainstLine(const Canvas& doc, Vec2 a, Vec2 b) {
    LineSpread out;
    const Vec2 dir = (b - a) / (b - a).Length();
    for (const auto& [key, tile] : doc.ActiveLayer()->Grid().Tiles()) {
        const int32_t left = SparseGrid::KeyToTileX(key) * Tile::SIZE;
        const int32_t top = SparseGrid::KeyToTileY(key) * Tile::SIZE;
        const Color32* data = tile->Data();
        for (int32_t y = 0; y < Tile::SIZE; ++y) {
            for (int32_t x = 0; x < Tile::SIZE; ++x) {
                if (data[static_cast<size_t>(y) * Tile::SIZE + x].a == 0) {
                    continue;
                }
                const Vec2 p(left + x + 0.5, top + y + 0.5);
                out.max_distance = std::max(out.max_distance, std::abs(Cross(p - a, dir)));
                out.max_along = std::max(out.max_along, (p.x - a.x) * dir.x + (p.y - a.y) * dir.y);
                ++out.painted;
            }
        }
    }
    return out;
}

// Teste 4 — perspectiva de um ponto: o painel liga, o ponto de fuga nasce no centro e se arrasta
// com a Régua; o traço na direção dele fica na linha de fuga; na horizontal, sai horizontal.
void TestPerspective() {
    std::cout << "[4] perspectiva: ponto de fuga, linha de fuga e horizontal..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const Canvas& doc = *w.canvas.GetCanvas();

    w.Select(ToolId::Ruler);
    w.ChooseGuide(GuideKind::Perspective1);
    assert(w.Guide().kind == GuideKind::Perspective1 && w.Guide().Snaps());
    assert(SamePoint(w.Guide().vanishing[0], Vec2(doc.Width() * 0.5, doc.Height() * 0.5)));

    const QPoint vp_screen = w.center + QPoint(120, -90);
    w.Drag({w.ToScreen(w.Guide().vanishing[0]), vp_screen});   // pela alça
    const Vec2 vp = w.ToCanvas(vp_screen);
    assert(SamePoint(w.Guide().vanishing[0], vp));
    const QPoint vp_far = w.center + QPoint(150, -110);
    w.Drag({vp_far});   // clique longe da alça: o ponto de fuga pula para lá
    assert(SamePoint(w.Guide().vanishing[0], w.ToCanvas(vp_far)));
    w.Drag({vp_far, vp_screen});
    assert(w.Hash() == blank);

    w.Select(ToolId::Pen);
    const QPoint start = w.center + QPoint(-100, 80);
    const Vec2 origin = w.ToCanvas(start);
    const QPoint toward = vp_screen - start;
    // Rumo ao ponto de fuga, com desvios para os lados.
    w.Drag({start, start + toward * 0.3 + QPoint(6, 5), start + toward * 0.5 + QPoint(-7, -4),
            start + toward * 0.7 + QPoint(5, 6)});
    const double radius = w.main.GetBrushEngine().Params().size * 0.5;
    constexpr double kEdgeSlackPx = 2.0;   // borda suave e arredondamento do carimbo
    const LineSpread spread = MeasureAgainstLine(doc, origin, vp);
    assert(spread.painted > 0);
    assert(spread.max_distance <= radius + kEdgeSlackPx);                // tudo sobre a linha de fuga
    assert(spread.max_along > (vp - origin).Length() * 0.5);            // e o traço andou de verdade
    w.canvas.Undo();

    // Movimento horizontal: fica na horizontal que passa pelo começo.
    w.Drag({start, start + QPoint(40, 4), start + QPoint(90, -6)});
    const LineSpread flat = MeasureAgainstLine(doc, origin, origin + Vec2(1, 0));
    assert(flat.painted > 0 && flat.max_distance <= radius + kEdgeSlackPx);
    w.canvas.Undo();
    assert(w.Hash() == blank);

    // Trocar para dois pontos reposiciona; voltar a um ponto também (a posição é por tipo).
    w.ChooseGuide(GuideKind::Perspective2);
    assert(w.Guide().VanishingCount() == 2 && w.Guide().Snaps());
    assert(w.Guide().vanishing[0].x < 0 && w.Guide().vanishing[1].x > doc.Width());
    w.ChooseGuide(GuideKind::Off);
    assert(!w.Guide().Snaps());
}

// Teste 5 — régua livre: o traço cai em cima da régua, onde quer que comece; arrastar pelo corpo
// move a régua inteira sem mudar o ângulo; a régua reta (paralelas) continua como era.
void TestFreeRuler() {
    std::cout << "[5] regua livre: traco sobre a regua; mover pelo corpo..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const QPoint left = w.center + QPoint(-100, -30);
    const QPoint right = w.center + QPoint(100, -30);

    // O traço reto feito à mão, na altura da régua.
    w.Drag({w.center + QPoint(-60, -30), w.center + QPoint(-30, -30), w.center + QPoint(0, -30),
            w.center + QPoint(50, -30)});
    const uint64_t on_the_ruler = w.Hash();
    w.canvas.Undo();

    w.Select(ToolId::Ruler);
    w.ChooseGuide(GuideKind::RulerOnLine);
    w.Drag({left, right});
    assert(w.Guide().kind == GuideKind::RulerOnLine && w.Guide().Snaps());   // o tipo escolhido fica

    // Traço torto, começando 40 px abaixo da régua: sai reto e em cima dela.
    w.Select(ToolId::Pen);
    w.Drag({w.center + QPoint(-60, 10), w.center + QPoint(-30, 25), w.center + QPoint(0, -5),
            w.center + QPoint(50, 30)});
    assert(w.Hash() == on_the_ruler);
    w.canvas.Undo();
    assert(w.Hash() == blank);

    // Pelo corpo: as duas pontas andam o mesmo tanto.
    w.Select(ToolId::Ruler);
    const QPoint delta(20, 45);
    w.Drag({w.center + QPoint(10, -30), w.center + QPoint(10, -30) + delta});
    assert(SamePoint(w.Guide().Selected()->a, w.ToCanvas(left + delta)));
    assert(SamePoint(w.Guide().Selected()->b, w.ToCanvas(right + delta)));
    assert(w.Guide().kind == GuideKind::RulerOnLine && w.Hash() == blank);

    // A régua reta de antes segue valendo: com ela o traço fica na altura em que começou.
    w.ChooseGuide(GuideKind::Ruler);
    w.Select(ToolId::Pen);
    w.Drag({w.center + QPoint(-60, -30), w.center + QPoint(-30, -12), w.center + QPoint(0, -41),
            w.center + QPoint(50, -20)});
    assert(w.Hash() == on_the_ruler);
    w.canvas.Undo();
}

// Teste 6 — F41g: cada arraste no vazio é mais uma régua; o clique direito numa exclui só ela, e os
// botões do painel excluem a escolhida e todas, sem tocar documento nem histórico.
void TestSeveralRulers() {
    std::cout << "[6] varias reguas: desenhar, clique direito e botoes do painel..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const size_t steps = w.UndoSteps();
    w.Select(ToolId::Ruler);
    for (const int y : {-120, -40, 40}) {
        w.Drag({w.center + QPoint(-100, y), w.center + QPoint(100, y)});
    }
    assert(w.Guide().rulers.size() == 3 && w.Guide().selected == 2);

    const auto menu_at = [&w](QPoint at) {
        emit w.canvas.canvasContextMenuRequested(w.canvas.mapToGlobal(at));
        QApplication::processEvents();
        return qobject_cast<QMenu*>(QApplication::activePopupWidget());
    };
    const auto close_popup = []() {
        QApplication::activePopupWidget()->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    };
    QMenu* menu = menu_at(w.center + QPoint(0, -40));
    assert(menu && menu->objectName() == "menuRegua" && menu->actions().size() == 2);
    menu->actions()[0]->trigger();
    close_popup();
    assert(w.Guide().rulers.size() == 2);   // foi a do meio
    assert(SamePoint(w.Guide().rulers[0].a, w.ToCanvas(w.center + QPoint(-100, -120))));
    assert(SamePoint(w.Guide().rulers[1].a, w.ToCanvas(w.center + QPoint(-100, 40))));
    menu = menu_at(w.center + QPoint(0, -40));   // ali não há mais régua: o menu de sempre
    assert(!menu || menu->objectName() != "menuRegua");
    close_popup();

    w.Drag({w.center + QPoint(0, -120), w.center + QPoint(0, -150)});   // pegar uma a escolhe
    assert(w.Guide().selected == 0);
    w.panel.GuideOptions().remove_ruler->click();
    assert(w.Guide().rulers.size() == 1 && SamePoint(w.Guide().rulers[0].a, w.ToCanvas(w.center + QPoint(-100, 40))));
    w.Drag({w.center + QPoint(-100, 90), w.center + QPoint(100, 90)});
    w.ChooseGuide(GuideKind::Off);
    w.panel.GuideOptions().remove_all_rulers->click();   // escondidas não se apagam às cegas
    assert(w.Guide().rulers.size() == 2);
    w.ChooseGuide(GuideKind::Ruler);
    w.panel.GuideOptions().remove_all_rulers->click();
    assert(w.Guide().rulers.empty() && !w.Guide().Snaps());
    assert(w.Hash() == blank && w.UndoSteps() == steps);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestModel();
    TestRulerTool();
    TestStrokeFollowsRuler();
    TestPerspective();
    TestFreeRuler();
    TestSeveralRulers();

    std::cout << "[PASS] GuideUi: all 6 checks passed." << std::endl;
    return 0;
}
