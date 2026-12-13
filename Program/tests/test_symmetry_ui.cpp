// F41e — simetria do traço (espelho, quatro cantos e radial). Aqui: o modelo puro (cópias de cada
// modo, coeficientes exatos nos eixos e quartos de volta, ângulo da ponta) e, na StartMain real por
// eventos de mouse, que um traço com simetria deixa os mesmos pixels dos traços feitos um a um à
// mão nos pontos transformados, que o gesto inteiro é um passo de desfazer, que a alça do centro e
// o atalho funcionam e que a simetria se combina com a régua.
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
#include <QMouseEvent>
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

    assert(ShortcutActionFromKey("paint.toggle_symmetry") == ShortcutAction::ToggleSymmetry);
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    ToolPanelWidget& panel;
    BrushEngine& engine;
    Vec2 center;   // centro da folha, em px de canvas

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
    // recarrega os parâmetros dela, então vale de novo a cada troca.
    void UseTestBrushSize() {
        BrushParams params = engine.Params();
        params.size = kTestBrushSize;
        engine.SetParams(params);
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

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestModel();
    TestMatchesStrokesDoneByHand();
    TestPanelCenterAndToggle();
    TestSymmetryWithRuler();

    std::cout << "[PASS] SymmetryUi: all 4 checks passed." << std::endl;
    return 0;
}
