// F41e — simetria do traço (espelho, quatro cantos e radial). Aqui: o modelo puro (cópias de cada
// modo, coeficientes exatos nos eixos e quartos de volta, ângulo da ponta) e, na StartMain real por
// eventos de mouse, que um traço com simetria deixa os mesmos pixels dos traços feitos um a um à
// mão nos pontos transformados, que o gesto inteiro é um passo de desfazer, que a alça do centro e
// o atalho funcionam, que a simetria se combina com a régua, que o espelho livre aceita qualquer
// ângulo e várias linhas, que a reta com Shift também sai nas cópias, e que numa sala do Draw Coop
// o anfitrião, refazendo o traço com as cópias, chega aos mesmos pixels da tela (F41f). F41g: linhas
// de espelho soltas, cada uma com seu lugar e ângulo, que copiam só o original; uma linha só é igual
// ao espelho comum.
#include "../src/net/coop_authority.hpp"
#include "../src/tools/stroke_symmetry.hpp"
#include "../src/ui/canvas/canvas_guide_handler.hpp"
#include "../src/ui/canvas/canvas_symmetry_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/shortcuts/shortcut_actions.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 900;
constexpr int kTestWindowHeight = 700;
constexpr double kEps = 1e-9;
constexpr double kFullTurnDeg = 360.0;
constexpr double kTestBrushSize = 10.0;
constexpr uint16_t kRoomGuestId = 1;
constexpr int kRoomRadialCount = 6;
constexpr int kCatchUpWaitMs = 120;   // vários tiques do timer de catch-up (16 ms)

bool SamePoint(Vec2 a, Vec2 b) {
    return std::abs(a.x - b.x) < kEps && std::abs(a.y - b.y) < kEps;
}

double WrapDegrees(double angle_deg) {
    const double wrapped = std::fmod(angle_deg, kFullTurnDeg);
    return wrapped < 0 ? wrapped + kFullTurnDeg : wrapped;
}

// Teste 1 — modelo puro: quantas cópias cada modo gera, para onde cada uma leva um ponto, e o
// ângulo da ponta e da caneta em cada cópia.
void TestModel() {
    std::cout << "[1] modelo: copias por modo, pontos exatos e angulos..." << std::endl;
    SymmetrySettings settings;
    settings.center = Vec2(100, 50);
    assert(SymmetryCopies(settings).empty());

    const Vec2 p(130, 40);
    settings.mode = SymmetryMode::LeftRight;
    auto copies = SymmetryCopies(settings);
    assert(copies.size() == 1 && copies[0].reflects);
    Vec2 q = copies[0].Apply(p, settings.center);
    assert(q.x == 70 && q.y == 40);   // exato, sem erro de seno e cosseno

    settings.mode = SymmetryMode::TopBottom;
    copies = SymmetryCopies(settings);
    q = copies[0].Apply(p, settings.center);
    assert(copies.size() == 1 && q.x == 130 && q.y == 60);

    settings.mode = SymmetryMode::Quadrants;
    copies = SymmetryCopies(settings);
    assert(copies.size() == 3);
    q = copies[2].Apply(p, settings.center);
    assert(q.x == 70 && q.y == 60 && !copies[2].reflects);   // os dois espelhos = meia volta

    settings.mode = SymmetryMode::Radial;
    settings.radial_count = 4;
    copies = SymmetryCopies(settings);
    assert(copies.size() == 3);
    q = copies[0].Apply(p, settings.center);   // um quarto de volta, exato
    assert(q.x == 110 && q.y == 80);

    settings.radial_count = 6;
    copies = SymmetryCopies(settings);
    assert(copies.size() == 5);
    const double radius = (p - settings.center).Length();
    for (const SymmetryCopy& copy : copies) {
        assert(std::abs((copy.Apply(p, settings.center) - settings.center).Length() - radius) < kEps);
    }
    settings.radial_count = 99;   // fora da faixa: grampeado
    assert(SymmetryCopies(settings).size() == kMaxRadialCount - 1);
    assert(ClampRadialCount(0) == kMinRadialCount);

    // Ponta e caneta: no giro somam o ângulo; no espelho refletem no eixo.
    const SymmetryCopy quarter = SymmetryCopies(SymmetrySettings{SymmetryMode::Radial, 4, Vec2()})[0];
    assert(std::abs(quarter.ApplyTipAngleDeg(30, false) - 120) < kEps);
    assert(std::abs(quarter.ApplyTipAngleDeg(30, true) - 30) < kEps);   // seguindo a direção, só a parte fixa
    assert(std::abs(quarter.ApplyAzimuth(0.25) - (0.25 + kPi * 0.5)) < kEps);
    const SymmetryCopy mirror = SymmetryCopies(SymmetrySettings{SymmetryMode::LeftRight, 0, Vec2()})[0];
    assert(std::abs(mirror.ApplyTipAngleDeg(30, false) - 150) < kEps);
    assert(std::abs(mirror.ApplyTipAngleDeg(30, true) + 30) < kEps);
    assert(std::abs(mirror.ApplyAzimuth(0.25) - (kPi - 0.25)) < kEps);

    // Espelho livre: uma linha em pé de fábrica (igual ao espelho esquerda ↔ direita, exato).
    SymmetrySettings free_lines;
    free_lines.mode = SymmetryMode::FreeLines;
    free_lines.center = Vec2(100, 50);
    copies = SymmetryCopies(free_lines);
    assert(copies.size() == 1 && copies[0].reflects);
    q = copies[0].Apply(p, free_lines.center);
    assert(q.x == 70 && q.y == 40);
    free_lines.axis_angle_rad = kPi * 0.25;   // linha a 45°: troca os eixos, também exato
    q = SymmetryCopies(free_lines)[0].Apply(p, free_lines.center);
    assert(q.x == 90 && q.y == 80);
    // Ângulo qualquer: quem está na linha não sai do lugar, e espelhar duas vezes devolve o ponto.
    free_lines.axis_angle_rad = 0.4;
    const SymmetryCopy tilted = SymmetryCopies(free_lines)[0];
    const Vec2 on_axis = free_lines.center + Vec2(std::cos(0.4), std::sin(0.4)) * 37.0;
    assert(SamePoint(tilted.Apply(on_axis, free_lines.center), on_axis));
    assert(SamePoint(tilted.Apply(tilted.Apply(p, free_lines.center), free_lines.center), p));
    assert(!SamePoint(tilted.Apply(p, free_lines.center), p));
    // Várias linhas: um espelho por linha mais os giros entre elas.
    free_lines.line_count = 3;
    copies = SymmetryCopies(free_lines);
    assert(copies.size() == 5);
    assert(std::abs(free_lines.LineAngle(1) - (0.4 + kPi / 3)) < kEps);
    free_lines.line_count = 99;
    assert(SymmetryCopies(free_lines).size() == 2 * kMaxFreeLineCount - 1);

    assert(ShortcutActionFromKey("paint.toggle_symmetry") == ShortcutAction::ToggleSymmetry);
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    ToolPanelWidget& panel;
    BrushEngine& engine;
    Vec2 center;   // centro da folha, em px de canvas
    BrushParams pen;
    bool has_pen = false;

    Window()
        : canvas(*InitWindow(main).GetCanvasWidget()),
          panel(*main.GetToolPanelWidget()),
          engine(main.GetBrushEngine()) {
        canvas.ZoomReset();   // 100%, sem giro: px de tela e de canvas diferem só por um deslocamento
        QApplication::processEvents();
        center = Vec2(canvas.GetCanvas()->Width() * 0.5, canvas.GetCanvas()->Height() * 0.5);
        UseTestBrushSize();
    }

    // Tamanho conhecido (o pincel gravado varia entre execuções): as cópias não se encostam.
    // Direto no motor, sem passar pelo painel, para não ficar gravado. Escolher a ferramenta
    // recarrega os parâmetros gravados, que outro teste rodando ao mesmo tempo pode ter mudado:
    // a caneta volta a ser sempre a mesma, a da abertura da janela com o tamanho de teste.
    void UseTestBrushSize() {
        if (!has_pen) {
            pen = engine.Params();
            pen.size = kTestBrushSize;
            has_pen = true;
        }
        engine.SetParams(pen);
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

    void Select(ToolId id) {
        panel.SelectTool(id);
        QApplication::processEvents();
        UseTestBrushSize();
    }

    void Mouse(QEvent::Type type, Vec2 canvas_point) {
        const Vec2 s = canvas.CanvasToScreen(canvas_point, Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
        const QPointF at(s.x, s.y);
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, at, at, Qt::LeftButton, held, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &ev);
    }

    // Aperta no primeiro ponto (px de canvas), passa pelos do meio e solta no último.
    void Drag(const std::vector<Vec2>& path) {
        for (size_t i = 0; i < path.size(); ++i) {
            Mouse(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, path[i]);
        }
        Mouse(QEvent::MouseButtonRelease, path.back());
        QApplication::processEvents();
    }

    // Como o teclado de verdade: o evento do próprio Shift traz o estado de ANTES da tecla
    // (QKeyEvent::modifiers() inverte o bit para devolver o de depois).
    void Shift(bool down) {
        QKeyEvent ev(down ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_Shift,
                     down ? Qt::NoModifier : Qt::ShiftModifier);
        QApplication::sendEvent(&canvas, &ev);
    }

    void ChooseSymmetry(SymmetryMode mode) {
        QComboBox* combo = panel.SymmetryCombo();
        const int index = combo->findData(static_cast<int>(mode));
        assert(index >= 0);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
        QApplication::processEvents();
    }

    // O mesmo gesto feito à mão: o traço original e depois um traço por cópia, cada um com os
    // pontos transformados e o ângulo de ponta que a cópia usa. Devolve o hash e desfaz tudo.
    uint64_t ByHand(const std::vector<Vec2>& path, const SymmetrySettings& settings) {
        const BrushParams original = engine.Params();
        size_t strokes = 1;
        Drag(path);
        for (const SymmetryCopy& copy : SymmetryCopies(settings)) {
            BrushParams params = original;
            params.tip_angle_deg = WrapDegrees(copy.ApplyTipAngleDeg(original.tip_angle_deg, original.follow_direction));
            engine.SetParams(params);
            std::vector<Vec2> mapped;
            for (const Vec2& point : path) {
                mapped.push_back(copy.Apply(point, settings.center));
            }
            Drag(mapped);
            ++strokes;
        }
        engine.SetParams(original);
        const uint64_t hash = Hash();
        for (size_t i = 0; i < strokes; ++i) {
            canvas.Undo();
        }
        return hash;
    }

    [[nodiscard]] const SymmetrySettings& Symmetry() { return CanvasSymmetryHandler::Settings(canvas); }
    [[nodiscard]] SymmetryMode PanelMode() const {
        return static_cast<SymmetryMode>(panel.SymmetryCombo()->currentData().toInt());
    }
    [[nodiscard]] size_t UndoSteps() { return canvas.History().UndoSteps(); }
    uint64_t Hash() { return TestHash::HashCanvasPixels(*canvas.GetCanvas()); }

    [[nodiscard]] size_t PaintedPixels() {
        size_t painted = 0;
        for (const auto& [key, tile] : canvas.GetCanvas()->ActiveLayer()->Grid().Tiles()) {
            const Color32* data = tile->Data();
            for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
                painted += data[i].a != 0 ? 1 : 0;
            }
        }
        return painted;
    }
};

// Traço torto, num canto da folha, longe dos eixos: as cópias não se encostam.
std::vector<Vec2> CornerStroke(Vec2 center) {
    return {center + Vec2(-110, -90), center + Vec2(-90, -75), center + Vec2(-70, -95), center + Vec2(-45, -70)};
}

// Teste 2 — cada modo exato (espelhos, quatro cantos, radial de 4) deixa os mesmos pixels dos
// traços feitos um a um à mão; o gesto é um passo de desfazer; desligada, é o traço de sempre.
void TestMatchesStrokesDoneByHand() {
    std::cout << "[2] simetria = os mesmos tracos feitos a mao; um passo de desfazer..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const std::vector<Vec2> path = CornerStroke(w.center);

    w.Drag(path);
    const uint64_t single = w.Hash();
    assert(single != blank);
    w.canvas.Undo();
    assert(w.Symmetry().mode == SymmetryMode::Off && SamePoint(w.Symmetry().center, w.center));

    struct Case {
        SymmetryMode mode;
        int radial_count;
    };
    const Case cases[] = {{SymmetryMode::LeftRight, kDefaultRadialCount},
                          {SymmetryMode::TopBottom, kDefaultRadialCount},
                          {SymmetryMode::Quadrants, kDefaultRadialCount},
                          {SymmetryMode::Radial, 4}};
    for (const Case& c : cases) {
        SymmetrySettings settings{c.mode, c.radial_count, w.center};
        const uint64_t by_hand = w.ByHand(path, settings);
        assert(w.Hash() == blank && by_hand != single && by_hand != blank);

        CanvasSymmetryHandler::SetMode(w.canvas, c.mode, c.radial_count);
        assert(w.PanelMode() == c.mode);   // o painel acompanha o canvas
        const size_t steps = w.UndoSteps();
        w.Drag(path);
        assert(w.Hash() == by_hand);
        assert(w.UndoSteps() == steps + 1);   // todas as cópias num passo
        w.canvas.Undo();
        assert(w.Hash() == blank);
        w.canvas.Redo();
        assert(w.Hash() == by_hand);
        w.canvas.Undo();
        CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, c.radial_count);
    }

    w.Drag(path);   // desligada: o traço de sempre
    assert(w.Hash() == single);
    w.canvas.Undo();
}

// Teste 3 — painel, radial de 6, alça do centro e atalho de ligar/desligar.
void TestPanelCenterAndToggle() {
    std::cout << "[3] painel, radial de 6, centro arrastado e atalho..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const std::vector<Vec2> path = CornerStroke(w.center);
    w.Drag(path);
    const size_t single_pixels = w.PaintedPixels();
    w.canvas.Undo();

    w.Select(ToolId::Ruler);
    assert(w.panel.RadialCountSpin()->parentWidget()->isHidden());   // só com o radial
    w.ChooseSymmetry(SymmetryMode::Radial);
    assert(w.Symmetry().mode == SymmetryMode::Radial && w.Symmetry().radial_count == kDefaultRadialCount);
    assert(!w.panel.RadialCountSpin()->parentWidget()->isHidden());
    w.panel.RadialCountSpin()->setValue(8);
    QApplication::processEvents();
    assert(w.Symmetry().radial_count == 8);
    w.panel.RadialCountSpin()->setValue(kDefaultRadialCount);
    QApplication::processEvents();

    // Seis traços que não se encostam: seis vezes a tinta de um (a rasterização varia pouco com o giro).
    w.Select(ToolId::Pen);
    w.Drag(path);
    constexpr double kRadialPixelTolerance = 0.1;
    const double ratio = static_cast<double>(w.PaintedPixels()) / static_cast<double>(single_pixels);
    assert(std::abs(ratio - kDefaultRadialCount) < kDefaultRadialCount * kRadialPixelTolerance);
    w.canvas.Undo();
    assert(w.Hash() == blank);

    // A alça do centro, com a Régua: o espelho passa a valer em volta do ponto novo.
    w.Select(ToolId::Ruler);
    w.ChooseSymmetry(SymmetryMode::LeftRight);
    const Vec2 moved = w.center + Vec2(40, 25);
    w.Drag({w.center, moved});
    assert(SamePoint(w.Symmetry().center, moved));
    assert(w.Hash() == blank && CanvasGuideHandler::Guide(w.canvas).kind == GuideKind::Off);   // não virou régua
    w.Select(ToolId::Pen);
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, kDefaultRadialCount);
    const uint64_t moved_by_hand = w.ByHand(path, SymmetrySettings{SymmetryMode::LeftRight, kDefaultRadialCount, moved});
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::LeftRight, kDefaultRadialCount);
    w.Drag(path);
    assert(w.Hash() == moved_by_hand);
    w.canvas.Undo();

    // Atalho: desliga e religa no mesmo modo, com o mesmo centro; o painel acompanha.
    CanvasSymmetryHandler::Toggle(w.canvas);
    assert(w.Symmetry().mode == SymmetryMode::Off && w.PanelMode() == SymmetryMode::Off);
    CanvasSymmetryHandler::Toggle(w.canvas);
    assert(w.Symmetry().mode == SymmetryMode::LeftRight && w.PanelMode() == SymmetryMode::LeftRight);
    assert(SamePoint(w.Symmetry().center, moved));
    assert(w.Hash() == blank);
}

// Teste 4 — simetria e régua juntas: o ponto é encaixado na régua e depois copiado, então o traço
// torto sai reto dos dois lados.
void TestSymmetryWithRuler() {
    std::cout << "[4] simetria + regua: reto dos dois lados..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const Vec2 start = w.center + Vec2(-110, -40);
    const std::vector<Vec2> wobbly = {start, start + Vec2(25, 12), start + Vec2(50, -9), start + Vec2(80, 14)};
    const std::vector<Vec2> straight = {start, start + Vec2(25, 0), start + Vec2(50, 0), start + Vec2(80, 0)};
    const SymmetrySettings mirror{SymmetryMode::LeftRight, kDefaultRadialCount, w.center};
    const uint64_t straight_both_sides = w.ByHand(straight, mirror);
    assert(w.Hash() == blank);

    w.Select(ToolId::Ruler);
    w.Drag({w.center + Vec2(-60, 100), w.center + Vec2(60, 100)});   // régua horizontal
    assert(CanvasGuideHandler::Guide(w.canvas).Snaps());
    w.ChooseSymmetry(SymmetryMode::LeftRight);
    w.Select(ToolId::Pen);
    w.Drag(wobbly);
    assert(w.Hash() == straight_both_sides);
    w.canvas.Undo();
    assert(w.Hash() == blank);
}

// Teste 5 — espelho livre: de fábrica é uma linha em pé; a alça gira a linha (Shift em passos de
// 15°), o painel acompanha e manda o ângulo e a quantidade de linhas; o traço bate com o feito à mão.
void TestFreeMirror() {
    std::cout << "[5] espelho livre: angulo pela alca e pelo painel, varias linhas..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const std::vector<Vec2> path = CornerStroke(w.center);
    w.Drag(path);
    const size_t single_pixels = w.PaintedPixels();
    w.canvas.Undo();
    const uint64_t left_right = w.ByHand(path, SymmetrySettings{SymmetryMode::LeftRight, kDefaultRadialCount, w.center});

    w.Select(ToolId::Ruler);
    assert(w.panel.AxisAngleSpin()->parentWidget()->isHidden());   // só com o espelho livre
    w.ChooseSymmetry(SymmetryMode::FreeLines);
    assert(w.Symmetry().mode == SymmetryMode::FreeLines && w.Symmetry().line_count == kMinFreeLineCount);
    assert(!w.panel.AxisAngleSpin()->parentWidget()->isHidden());
    constexpr double kUprightDeg = 90.0;
    assert(std::abs(w.panel.AxisAngleSpin()->value() - kUprightDeg) < kEps);
    w.Select(ToolId::Pen);
    w.Drag(path);
    assert(w.Hash() == left_right);   // linha em pé = espelho esquerda ↔ direita
    w.canvas.Undo();

    // A alça do ângulo fica sobre a linha, abaixo do centro; levá-la para a diagonal dá 45°.
    w.Select(ToolId::Ruler);
    const Vec2 handle = w.center + Vec2(0, kSymmetryAngleHandleDistancePx);
    w.Drag({handle, w.center + Vec2(60, 60)});
    constexpr double kDiagonalDeg = 45.0;
    assert(std::abs(w.Symmetry().axis_angle_rad - DegToRad(kDiagonalDeg)) < kEps);
    assert(std::abs(w.panel.AxisAngleSpin()->value() - kDiagonalDeg) < kEps);   // o painel acompanha
    assert(SamePoint(w.Symmetry().center, w.center) && w.Hash() == blank);
    assert(CanvasGuideHandler::Guide(w.canvas).kind == GuideKind::Off);   // não virou régua

    SymmetrySettings diagonal = w.Symmetry();
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, kDefaultRadialCount);
    w.Select(ToolId::Pen);
    const uint64_t diagonal_by_hand = w.ByHand(path, diagonal);
    assert(diagonal_by_hand != left_right && diagonal_by_hand != blank);
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::FreeLines, kDefaultRadialCount);
    w.Drag(path);
    assert(w.Hash() == diagonal_by_hand);
    w.canvas.Undo();

    // Shift: o ângulo cai no múltiplo de 15° mais próximo.
    w.Select(ToolId::Ruler);
    w.Shift(true);
    w.Drag({w.center + Vec2(1, 1) * (kSymmetryAngleHandleDistancePx / std::sqrt(2.0)), w.center + Vec2(80, 10)});
    w.Shift(false);
    constexpr double kAngleStepDeg = 15.0;
    const double steps = RadToDeg(w.Symmetry().axis_angle_rad) / kAngleStepDeg;
    assert(std::abs(steps - std::round(steps)) < kEps);

    // Pelo painel: ângulo e quantidade de linhas.
    constexpr double kPanelAngleDeg = 30.0;
    w.panel.AxisAngleSpin()->setValue(kPanelAngleDeg);
    QApplication::processEvents();
    assert(std::abs(w.Symmetry().axis_angle_rad - DegToRad(kPanelAngleDeg)) < kEps);
    constexpr int kThreeLines = 3;
    w.panel.FreeLineCountSpin()->setValue(kThreeLines);
    QApplication::processEvents();
    assert(w.Symmetry().line_count == kThreeLines);

    // Três linhas = seis traços (o original, três espelhos e dois giros), num passo de desfazer.
    w.Select(ToolId::Pen);
    const size_t undo_steps = w.UndoSteps();
    w.Drag(path);
    constexpr double kPixelTolerance = 0.1;
    constexpr int kStrokesOfThreeLines = 2 * kThreeLines;
    const double ratio = static_cast<double>(w.PaintedPixels()) / static_cast<double>(single_pixels);
    assert(std::abs(ratio - kStrokesOfThreeLines) < kStrokesOfThreeLines * kPixelTolerance);
    assert(w.UndoSteps() == undo_steps + 1);
    w.canvas.Undo();
    assert(w.Hash() == blank);
}

// Teste 6 — reta com Shift (do último ponto até o clique): sai em todas as cópias, com os mesmos
// pixels das retas feitas uma a uma à mão, e a reta com as cópias é um passo de desfazer.
void TestShiftLineIsMirrored() {
    std::cout << "[6] reta com Shift sai nas copias; um passo de desfazer..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const Vec2 from = w.center + Vec2(-110, -90);
    const Vec2 to = w.center + Vec2(-45, -30);
    // Um toque deixa o ponto de onde a reta sai; Shift + clique traça a reta até ali.
    const auto dot_and_line = [&w](Vec2 start, Vec2 end) {
        w.Drag({start});
        w.Shift(true);
        w.Drag({end});
        w.Shift(false);
    };

    dot_and_line(from, to);
    const uint64_t single = w.Hash();
    assert(single != blank);
    w.canvas.Undo();
    w.canvas.Undo();
    assert(w.Hash() == blank);

    for (const SymmetryMode mode : {SymmetryMode::LeftRight, SymmetryMode::Quadrants}) {
        const SymmetrySettings settings{mode, kDefaultRadialCount, w.center};
        // À mão, sem simetria: o ponto e a reta do original e depois os de cada cópia.
        size_t by_hand_steps = 2;
        dot_and_line(from, to);
        for (const SymmetryCopy& copy : SymmetryCopies(settings)) {
            dot_and_line(copy.Apply(from, settings.center), copy.Apply(to, settings.center));
            by_hand_steps += 2;
        }
        const uint64_t by_hand = w.Hash();
        assert(by_hand != single);
        for (size_t i = 0; i < by_hand_steps; ++i) {
            w.canvas.Undo();
        }
        assert(w.Hash() == blank);

        CanvasSymmetryHandler::SetMode(w.canvas, mode, kDefaultRadialCount);
        const size_t steps = w.UndoSteps();
        dot_and_line(from, to);
        assert(w.Hash() == by_hand);
        assert(w.UndoSteps() == steps + 2);   // o toque e a reta, cada um com as suas cópias
        w.canvas.Undo();                      // a reta e as cópias dela saem juntas
        assert(w.Hash() != by_hand && w.Hash() != blank);
        w.canvas.Redo();
        assert(w.Hash() == by_hand);
        w.canvas.Undo();
        w.canvas.Undo();
        assert(w.Hash() == blank);
        CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, kDefaultRadialCount);
    }
}

// Teste 7 — sala do Draw Coop (F41f). Os ganchos da sala entregam o traço a um CoopAuthority de
// verdade sobre um documento gêmeo, como o anfitrião faz com o que chega de um convidado: o começo
// do traço leva as cópias da simetria, e os dois documentos terminam com os mesmos pixels — com
// estabilizador (os tiques de catch-up também vão), na reta com Shift e com a simetria desligada.
// O fim do traço entrega os retratos de todos os ladrilhos que o anfitrião pintou.
void TestRoomReplaysCopies() {
    std::cout << "[7] na sala: o anfitriao refaz as copias e chega aos mesmos pixels da tela..." << std::endl;
    Window w;
    Canvas& doc = *w.canvas.GetCanvas();
    const int layer_id = doc.ActiveLayer()->Id();
    Canvas twin(doc.Width(), doc.Height(), 300.0);
    twin.GetLayer(0)->SetId(layer_id);
    const auto same_pixels = [&]() {
        return TestHash::HashCanvasPixels(twin) == TestHash::HashCanvasPixels(doc);
    };
    assert(doc.LayerCount() == 1 && same_pixels());

    Coop::CoopAuthority authority(twin, Coop::RoomMode::Free);
    uint32_t ref = 0;
    size_t copies_sent = 0;
    size_t tiles_committed = 0;
    const std::unordered_map<uint64_t, TilePtr>* tracked = nullptr;
    CanvasWidget::CoopEditHooks hooks;
    hooks.allow_stroke = [](int) { return true; };
    hooks.in_session = []() { return true; };
    hooks.stroke_begin = [&](int layer, const BrushParams& params, Color32 color, const StrokePoint& first) {
        Coop::StrokeBeginMsg begin{++ref, layer, params, color};
        begin.copies = w.canvas.LiveStrokeCopies();
        copies_sent = begin.copies.copies.size();
        tracked = &w.canvas.LiveStrokeOldTiles();   // o que a sala acompanha durante o traço
        const auto refused = authority.BeginRemoteStroke(kRoomGuestId, begin);
        assert(!refused);
        authority.AddRemotePoints(kRoomGuestId, Coop::StrokePointsMsg{ref, {first}});
    };
    hooks.stroke_point = [&](const StrokePoint& point) {
        authority.AddRemotePoints(kRoomGuestId, Coop::StrokePointsMsg{ref, {point}});
    };
    hooks.stroke_end = [&](int, const std::unordered_map<uint64_t, TilePtr>& old_tiles) {
        assert(&old_tiles == tracked);
        const auto commit = authority.EndRemoteStroke(kRoomGuestId, ref);
        assert(commit);
        tiles_committed = commit->tiles.size();
        for (const auto& [tx, ty] : commit->tiles) {
            assert(old_tiles.count(SparseGrid::MakeKey(tx, ty)) == 1);
        }
    };
    w.canvas.SetCoopEditHooks(std::move(hooks));

    // Radial de 6 (seno e cosseno comuns) com estabilizador forte, passando perto do centro: as
    // cópias se cruzam. A pausa antes de soltar deixa o catch-up pintar por conta própria.
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Radial, kRoomRadialCount);
    w.engine.SetStabilizerLevel(static_cast<int>(StabilizerLevel::S5));
    const std::vector<Vec2> path = {w.center + Vec2(-120, -30), w.center + Vec2(-80, 10), w.center + Vec2(-40, -15),
                                    w.center + Vec2(-8, 6)};
    for (size_t i = 0; i < path.size(); ++i) {
        w.Mouse(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, path[i]);
    }
    QElapsedTimer wait;
    wait.start();
    while (wait.elapsed() < kCatchUpWaitMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    w.Mouse(QEvent::MouseButtonRelease, path.back());
    QApplication::processEvents();
    assert(copies_sent == kRoomRadialCount - 1);
    assert(tiles_committed > 0 && w.PaintedPixels() > 0);
    assert(same_pixels());
    const size_t one_gesture = w.PaintedPixels();

    // Reta com Shift, espelhada: também vai com as cópias.
    w.engine.SetStabilizerLevel(0);
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::LeftRight, kDefaultRadialCount);
    w.Drag({w.center + Vec2(-150, 90)});
    w.Shift(true);
    w.Drag({w.center + Vec2(-60, 130)});
    w.Shift(false);
    assert(copies_sent == 1);
    assert(w.PaintedPixels() > one_gesture && same_pixels());

    // Linhas soltas fora do centro e em ângulos quaisquer (F41g): o deslocamento vai junto.
    w.Select(ToolId::Ruler);
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::LooseLines, kDefaultRadialCount);
    w.Drag({w.center + Vec2(-130, 60), w.center + Vec2(-20, 97)});
    w.Drag({w.center + Vec2(110, -90), w.center + Vec2(151, 33)});
    w.Select(ToolId::Pen);
    w.Drag(CornerStroke(w.center));
    assert(copies_sent == 3 && w.PaintedPixels() > one_gesture && same_pixels());

    // Simetria desligada: o traço comum de sempre, sem cópias na mensagem.
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, kDefaultRadialCount);
    w.Drag(CornerStroke(w.center));
    assert(copies_sent == 0 && same_pixels());

    w.canvas.SetCoopEditHooks({});
    while (w.UndoSteps() > 0) {
        w.canvas.Undo();
    }
}

// Teste 8 — F41g: linhas soltas. Modelo (cada linha no seu lugar, só o original copiado), e na
// janela: uma linha = espelho comum, desenhar, mover, girar, excluir, e trocar de documento.
void TestLooseLines() {
    std::cout << "[8] linhas soltas: cada uma no seu lugar, copiando so o original..." << std::endl;
    SymmetrySettings model;
    model.mode = SymmetryMode::LooseLines;
    model.center = Vec2(100, 50);
    assert(SymmetryCopies(model).empty());
    model.loose_lines = {{Vec2(20, 0), kPi / 2}, {Vec2(0, 200), 0}, {Vec2(10, 30), 0.4}};
    const Vec2 p(130, 40);
    const std::vector<SymmetryCopy> copies = SymmetryCopies(model);
    assert(copies.size() == 3);   // sem cópia de cópia
    Vec2 q = copies[0].Apply(p, model.center);
    assert(q.x == -90 && q.y == 40);   // exato
    q = copies[1].Apply(p, model.center);
    assert(q.x == 130 && q.y == 360);
    const Vec2 on_line = model.loose_lines[2].at + Vec2(std::cos(0.4), std::sin(0.4)) * 37.0;
    assert(SamePoint(copies[2].Apply(on_line, model.center), on_line));
    assert(SamePoint(copies[2].Apply(copies[2].Apply(p, model.center), model.center), p));
    assert(model.loose_lines[2].DistanceTo(on_line) < kEps && model.loose_lines[0].DistanceTo(p) == 110);
    model.loose_lines.assign(kMaxLooseLines + 5, MirrorLine{});
    assert(SymmetryCopies(model).size() == kMaxStrokeCopies);

    Window w;
    const uint64_t blank = w.Hash();
    const std::vector<Vec2> path = CornerStroke(w.center);
    const uint64_t left_right = w.ByHand(path, SymmetrySettings{SymmetryMode::LeftRight, kDefaultRadialCount, w.center});
    w.Select(ToolId::Ruler);
    const auto& options = w.panel.GuideOptions();
    assert(options.loose_row->isHidden());
    w.ChooseSymmetry(SymmetryMode::LooseLines);
    assert(!options.loose_row->isHidden() && options.free_row->isHidden());
    assert(w.Symmetry().loose_lines.size() == 1);   // já começa valendo
    w.Select(ToolId::Pen);
    w.Drag(path);
    assert(w.Hash() == left_right);   // uma linha em pé no meio = o espelho comum
    w.canvas.Undo();

    // Clique não cria; arrastar no vazio desenha mais uma, na direção do arraste.
    w.Select(ToolId::Ruler);
    const Vec2 second = w.center + Vec2(-140, 60);
    w.Drag({second});
    assert(w.Symmetry().loose_lines.size() == 1);
    w.Shift(true);
    w.Drag({second, second + Vec2(100, 6)});
    w.Shift(false);
    const std::vector<MirrorLine>& lines = w.Symmetry().loose_lines;
    assert(lines.size() == 2 && SamePoint(lines[1].at, second) && std::abs(lines[1].angle_rad) < kEps);
    w.Drag({w.center, w.center + Vec2(30, 0)});   // pelo meio: muda de lugar
    assert(SamePoint(lines[0].at, w.center + Vec2(30, 0)) && lines[0].angle_rad == kPi / 2);
    const Vec2 third = w.center + Vec2(120, 100);
    w.Drag({third, third + Vec2(50, 0)});
    w.Drag({third + Vec2(kSymmetryAngleHandleDistancePx, 0), third + Vec2(40, 40)});   // pelo anel: gira
    assert(lines.size() == 3 && std::abs(lines[2].angle_rad - kPi / 4) < kEps && SamePoint(lines[2].at, third));
    assert(w.Hash() == blank && CanvasGuideHandler::Guide(w.canvas).kind == GuideKind::Off);
    const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!shots.isEmpty()) {
        w.main.grab().save(shots + "/symmetry_loose.png");
    }

    // Três linhas = o original e três cópias dele, num passo de desfazer.
    const SymmetrySettings three = w.Symmetry();
    w.Select(ToolId::Pen);
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, kDefaultRadialCount);
    const uint64_t by_hand = w.ByHand(path, three);
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::LooseLines, kDefaultRadialCount);
    assert(w.Symmetry().loose_lines.size() == 3);   // desligar não perde as linhas
    const size_t undo_steps = w.UndoSteps();
    w.Drag(path);
    assert(w.Hash() == by_hand && w.UndoSteps() == undo_steps + 1);
    w.canvas.Undo();
    assert(w.Hash() == blank);

    // Com uma guia ligada, o arraste no vazio é da régua.
    w.Select(ToolId::Ruler);
    CanvasGuideHandler::SetKind(w.canvas, GuideKind::Ruler);
    w.Drag({w.center + Vec2(-60, -120), w.center + Vec2(0, -120)});
    assert(lines.size() == 3 && CanvasGuideHandler::Guide(w.canvas).rulers.size() == 1);
    CanvasGuideHandler::SetKind(w.canvas, GuideKind::Off);

    // Clique direito em qualquer parte da linha: exclui só ela.
    const Vec2 at = second + Vec2(-60, 0);
    const Vec2 s = w.canvas.CanvasToScreen(at, Vec2(w.canvas.width() * 0.5, w.canvas.height() * 0.5));
    emit w.canvas.canvasContextMenuRequested(w.canvas.mapToGlobal(QPointF(s.x, s.y).toPoint()));
    QApplication::processEvents();
    auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
    assert(menu && menu->objectName() == "menuRegua" && menu->actions().size() == 1);
    menu->actions()[0]->trigger();
    menu->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    assert(lines.size() == 2 && SamePoint(lines[1].at, third));

    // Outro documento: as linhas ficam no mesmo lugar em relação ao meio da folha, na ida e na volta.
    const std::shared_ptr<Canvas> first_doc = w.canvas.GetCanvas();
    const Vec2 from_middle = lines[0].at - w.center;
    w.canvas.SetCanvas(std::make_shared<Canvas>(500, 320, 300.0));
    assert(SamePoint(w.Symmetry().loose_lines[0].at, Vec2(250, 160) + from_middle));
    w.canvas.SetCanvas(first_doc);
    assert(SamePoint(w.Symmetry().loose_lines[0].at, w.center + from_middle));

    // Pelo painel: criar até o teto e tirar todas; sem linha, a simetria desliga e o painel mostra.
    for (size_t i = 0; i < kMaxLooseLines + 3; ++i) {
        options.add_line->click();
    }
    assert(lines.size() == kMaxLooseLines);
    for (const MirrorLine& line : lines) {
        assert(line.at.x < w.canvas.GetCanvas()->Width());
    }
    for (size_t i = 0; i < kMaxLooseLines; ++i) {
        options.remove_line->click();
    }
    assert(lines.empty() && w.Symmetry().mode == SymmetryMode::Off && w.PanelMode() == SymmetryMode::Off);
    options.remove_line->click();   // nada a tirar
    w.Select(ToolId::Pen);
    w.Drag(path);
    assert(w.Hash() != blank);
    w.canvas.Undo();
    assert(w.Hash() == blank);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestModel();
    TestMatchesStrokesDoneByHand();
    TestPanelCenterAndToggle();
    TestSymmetryWithRuler();
    TestFreeMirror();
    TestShiftLineIsMirrored();
    TestRoomReplaysCopies();
    TestLooseLines();

    std::cout << "[PASS] SymmetryUi: all 8 checks passed." << std::endl;
    return 0;
}
