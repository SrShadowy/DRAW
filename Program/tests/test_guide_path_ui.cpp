// F41d/F41g — régua em elipse e em curva, e várias réguas ao mesmo tempo. No modelo: o caminho passa onde devia, andar por ele não corta
// por dentro nem pula para outro trecho, e o gesto desenha, estica, move e cria/tira nós. No
// CanvasWidget real, por eventos de mouse: a ferramenta Régua não toca documento nem histórico, o
// traço fica em cima da guia mesmo com poucos eventos e estabilizador alto, a gravação e a sala
// recebem os mesmos pontos, e a forma automática não entra por cima. Com várias réguas, cada traço
// segue a mais próxima do começo, até o fim, e sai igual ao feito só com ela.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/stroke_session.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/renderer.hpp"
#include "../src/tools/ruler_edit.hpp"
#include "../src/ui/canvas/canvas_guide_handler.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "canvas_pixel_hash.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

constexpr double kOnPathPx = 0.1;       // folga da linha quebrada
constexpr double kEdgeSlackPx = 2.0;    // borda suave e arredondamento do carimbo
constexpr double kPenSize = 4;
constexpr int kHighStabilizer = 15;
constexpr double kStartMs = 1000;
constexpr double kMoveMs = 8;
constexpr double kHit = 9;
constexpr double kSlack = 4;

double Distance(Vec2 a, Vec2 b) { return (a - b).Length(); }

double DistanceToPath(const GuidePath& path, Vec2 p) { return Distance(path.At(path.Nearest(p)), p); }

Vec2 OnCircle(Vec2 center, double radius, double deg) {
    return center + Vec2(std::cos(DegToRad(deg)), std::sin(DegToRad(deg))) * radius;
}

void TestPath() {
    std::cout << "[1] caminho: elipse, curva pelos nos, volta e trechos vizinhos..." << std::endl;
    const GuideEllipse ellipse{Vec2(300, 200), 150, 40, DegToRad(30)};
    const GuidePath ring = GuidePath::OfEllipse(ellipse);
    for (int deg = 0; deg < 360; ++deg) {
        assert(DistanceToPath(ring, ellipse.At(DegToRad(deg))) < kOnPathPx);
    }
    // A conta dá a volta: uma volta depois é o mesmo lugar.
    assert(Distance(ring.At(50), ring.At(50 + ring.Length())) < 1e-6);
    assert(Distance(ring.At(-30), ring.At(ring.Length() - 30)) < 1e-6);

    // Uma volta inteira, 40 graus por evento: o comprimento andado é o do círculo.
    const Vec2 center(500, 500);
    const GuidePath circle = GuidePath::OfEllipse({center, 200, 200, 0});
    double along = circle.Nearest(OnCircle(center, 260, 0));
    const double begin = along;
    for (int deg = 40; deg <= 360; deg += 40) {
        along = circle.Follow(along, OnCircle(center, deg % 80 == 0 ? 120 : 320, deg));
        assert(Distance(circle.At(along), OnCircle(center, 200, deg)) < 1);
    }
    assert(std::abs(along - begin - circle.Length()) < 1);

    // Curva: passa por todos os nós, e duas pontas são uma reta.
    const std::vector<Vec2> nodes = {Vec2(0, 0), Vec2(100, 80), Vec2(110, 85), Vec2(300, 0), Vec2(320, 200)};
    const GuidePath curve = GuidePath::OfCurve(nodes);
    for (const Vec2& node : nodes) {
        assert(DistanceToPath(curve, node) < 1e-6);
    }
    for (size_t i = 0; i + 1 < nodes.size(); ++i) {
        const double inside = (curve.Nearest(nodes[i]) + curve.Nearest(nodes[i + 1])) / 2;
        assert(curve.CurveSpanAt(inside) == i);
    }
    const std::vector<Vec2> ends = {Vec2(10, 10), Vec2(110, 10)};
    assert(std::abs(GuidePath::OfCurve(ends).Length() - 100) < 1e-6);
    // Nós no mesmo lugar não quebram a conta.
    const std::vector<Vec2> same = {Vec2(5, 5), Vec2(5, 5), Vec2(50, 5)};
    assert(std::isfinite(GuidePath::OfCurve(same).Length()));
    const std::vector<Vec2> spot = {Vec2(5, 5), Vec2(5, 5)};
    const GuidePath dot = GuidePath::OfCurve(spot);
    assert(Distance(dot.At(dot.Follow(dot.Nearest(Vec2(9, 9)), Vec2(20, 20))), Vec2(5, 5)) < 1e-6);

    // Um "U" fundo e estreito: no alto de uma perna, encostar na outra não pula para ela.
    const std::vector<Vec2> u = {Vec2(0, 0), Vec2(0, 150), Vec2(0, 300), Vec2(20, 320),
                                 Vec2(40, 300), Vec2(40, 150), Vec2(40, 0)};
    const GuidePath deep = GuidePath::OfCurve(u);
    const double left = deep.Nearest(Vec2(0, 50));
    assert(std::abs(deep.At(deep.Follow(left, Vec2(38, 60))).x) < 5);
}

void TestSnap() {
    std::cout << "[2] encaixe: passa por todo o arco, sem cortar por dentro..." << std::endl;
    StrokeGuide guide;
    guide.kind = GuideKind::Ellipse;
    assert(!guide.Snaps());
    guide.rulers.push_back({.kind = GuideKind::Ellipse, .ellipse = {Vec2(300, 300), 100, 100, 0}});
    assert(guide.Snaps());
    GuideSnap snap;
    snap.Begin(guide, Vec2(450, 300), 6);
    assert(snap.OnPath() && Distance(snap.Origin(), Vec2(400, 300)) < kOnPathPx);
    Vec2 last = snap.Origin();
    const Vec2 end = snap.Apply(Vec2(300, 420));   // um quarto de volta num evento só
    assert(Distance(end, Vec2(300, 400)) < kOnPathPx);
    std::vector<Vec2> passed = snap.Passed();
    passed.push_back(end);
    assert(passed.size() > 40);
    for (const Vec2& p : passed) {
        assert(std::abs(Distance(p, Vec2(300, 300)) - 100) < kOnPathPx);
        assert(Distance(p, last) <= kGuidePathStepPx + 1e-6);
        last = p;
    }
    (void)snap.Apply(Vec2(300, 420));
    assert(snap.Passed().empty());   // parado, não anda
    snap.End();
    assert(!snap.OnPath());

    // A régua reta segue sem caminho nenhum.
    StrokeGuide ruler;
    ruler.kind = GuideKind::Ruler;
    ruler.rulers.push_back({.kind = ruler.kind});
    ruler.rulers[0].b = Vec2(100, 0);
    snap.Begin(ruler, Vec2(0, 50), 6);
    assert(snap.Active() && !snap.OnPath());
    (void)snap.Apply(Vec2(80, 60));
    assert(snap.Passed().empty());
}

void Gesture(RulerEdit& edit, StrokeGuide& guide, Vec2 from, Vec2 to, bool constrain = false) {
    edit.Press(guide, from, kHit);
    edit.Move(guide, to, kSlack, constrain);
    edit.Release(guide);
}

void TestEdit() {
    std::cout << "[3] gesto: desenhar, esticar, girar, mover, criar e tirar nos..." << std::endl;
    RulerEdit edit;
    StrokeGuide guide;
    guide.kind = GuideKind::Ellipse;
    Gesture(edit, guide, Vec2(10, 10), Vec2(12, 11));
    assert(guide.rulers.empty());   // clique não desenha
    Gesture(edit, guide, Vec2(100, 100), Vec2(300, 200));
    assert(guide.Selected() && Distance(guide.Selected()->ellipse.center, Vec2(200, 150)) < 1e-9);
    assert(guide.Selected()->ellipse.radius_x == 100 && guide.Selected()->ellipse.radius_y == 50);
    Gesture(edit, guide, Vec2(300, 150), Vec2(200, 290));   // a alça da direita, para baixo
    assert(std::abs(guide.Selected()->ellipse.radius_x - 140) < 1e-9 && guide.Selected()->ellipse.radius_y == 50);
    assert(std::abs(RadToDeg(guide.Selected()->ellipse.angle_rad) - 90) < 1e-6);
    Gesture(edit, guide, Vec2(200, 150), Vec2(260, 170));   // pelo meio
    assert(Distance(guide.Selected()->ellipse.center, Vec2(260, 170)) < 1e-9 && guide.Selected()->ellipse.radius_y == 50);
    const Vec2 rim = guide.Selected()->ellipse.At(kPi / 4);
    Gesture(edit, guide, rim, rim + Vec2(-30, 10));         // pelo contorno
    assert(Distance(guide.Selected()->ellipse.center, Vec2(230, 180)) < 1e-9);
    Gesture(edit, guide, Vec2(600, 600), Vec2(700, 640), true);   // outra, com Shift: círculo
    assert(guide.Selected()->ellipse.radius_x == 50 && guide.Selected()->ellipse.radius_y == 50);
    assert(Distance(guide.Selected()->ellipse.center, Vec2(650, 650)) < 1e-9);

    StrokeGuide curve;
    curve.kind = GuideKind::Curve;
    Gesture(edit, curve, Vec2(100, 100), Vec2(300, 100));
    assert(curve.Snaps() && curve.Selected()->curve_nodes.size() == 3);
    Gesture(edit, curve, Vec2(200, 100), Vec2(200, 180));   // entorta pelo meio
    assert(Distance(curve.Selected()->curve_nodes[1], Vec2(200, 180)) < 1e-9);
    const GuidePath path = curve.Selected()->Path();
    const Vec2 click = path.At(path.Length() * 3 / 4);
    Gesture(edit, curve, click, click);                     // clique na linha: nó novo ali
    assert(curve.Selected()->curve_nodes.size() == 4 && Distance(curve.Selected()->curve_nodes[2], click) < kOnPathPx);
    Gesture(edit, curve, click, click);                     // clique nele: sai
    assert(curve.Selected()->curve_nodes.size() == 3 && Distance(curve.Selected()->curve_nodes[1], Vec2(200, 180)) < 1e-9);
    Gesture(edit, curve, Vec2(100, 100), Vec2(100, 100));   // a ponta não sai
    assert(curve.Selected()->curve_nodes.size() == 3);
    Gesture(edit, curve, click, click + Vec2(15, 25));      // pelo corpo: todos andam
    assert(Distance(curve.Selected()->curve_nodes[0], Vec2(115, 125)) < 1e-9);
    assert(Distance(curve.Selected()->curve_nodes[2], Vec2(315, 125)) < 1e-9);

    // O tipo muda no meio do arraste: nada é mexido.
    edit.Press(curve, curve.Selected()->curve_nodes[1], kHit);
    curve.kind = GuideKind::Ellipse;
    assert(!edit.Move(curve, Vec2(0, 0), kSlack, false) && !edit.Release(curve));
}

struct Fixture {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(600, 400, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;
    double ms = kStartMs;

    Fixture() {
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(800, 600);
        widget->show();
        QApplication::processEvents();
        widget->SetActiveTool(ToolId::Pen);
        BrushParams params = engine.Params();
        params.size = kPenSize;
        engine.SetParams(params);
        engine.SetStabilizerLevel(kHighStabilizer);
        engine.SetActiveColor(Color32(20, 20, 20, 255));
    }

    void Send(QEvent::Type type, Vec2 at, Qt::MouseButtons buttons) {
        const Vec2 s = widget->CanvasToScreen(at, Vec2(widget->width() * 0.5, widget->height() * 0.5));
        QMouseEvent ev(type, QPointF(s.x, s.y), QPointF(s.x, s.y), Qt::LeftButton, buttons, Qt::NoModifier);
        ev.setTimestamp(static_cast<quint64>(ms));
        ms += kMoveMs;
        QApplication::sendEvent(widget.get(), &ev);
    }

    // `hold_ms`: tempo parado no fim, antes de soltar.
    void Drag(const std::vector<Vec2>& path, double hold_ms = 0) {
        Send(QEvent::MouseButtonPress, path.front(), Qt::LeftButton);
        for (size_t i = 1; i < path.size(); ++i) {
            Send(QEvent::MouseMove, path[i], Qt::LeftButton);
        }
        ms += hold_ms;
        Send(QEvent::MouseButtonRelease, path.back(), Qt::NoButton);
        CanvasStrokeHandler::SettlePendingStroke(*widget);
        QApplication::processEvents();
    }

    void DrawGuide(GuideKind kind, Vec2 from, Vec2 to) {
        CanvasGuideHandler::SetKind(*widget, kind);
        widget->SetActiveTool(ToolId::Ruler);
        Drag({from, to});
        widget->SetActiveTool(ToolId::Pen);
    }

    // Imagem da tela em DRAW_TEST_SHOTS, para conferir a olho.
    void Shot(const QString& name) const {
        const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
        if (!folder.isEmpty()) {
            widget->grab().save(folder + '/' + name + QStringLiteral(".png"));
        }
    }

    [[nodiscard]] GuidePath Path() const { return CanvasGuideHandler::Guide(*widget).Selected()->Path(); }
    [[nodiscard]] uint64_t Hash() const { return TestHash::HashCanvasPixels(*canvas); }
};

// O pixel pintado mais longe do caminho, e quantos foram pintados.
struct Spread {
    double farthest = 0;
    size_t painted = 0;
};

Spread MeasureInk(const Canvas& canvas, const GuidePath& path) {
    Spread out;
    for (const auto& [key, tile] : canvas.ActiveLayer()->Grid().Tiles()) {
        const Color32* data = tile->Data();
        for (int32_t i = 0; i < Tile::SIZE * Tile::SIZE; ++i) {
            if (data[i].a == 0) {
                continue;
            }
            const Vec2 p(SparseGrid::KeyToTileX(key) * Tile::SIZE + i % Tile::SIZE + 0.5,
                         SparseGrid::KeyToTileY(key) * Tile::SIZE + i / Tile::SIZE + 0.5);
            out.farthest = std::max(out.farthest, DistanceToPath(path, p));
            ++out.painted;
        }
    }
    return out;
}

bool InkAt(const Canvas& canvas, Vec2 p) {
    return canvas.ActiveLayer()->Grid().GetPixel(static_cast<int32_t>(p.x), static_cast<int32_t>(p.y)).a > 0;
}

std::vector<Vec2> RoughLap(Vec2 center) {
    std::vector<Vec2> lap;
    for (int deg = 0; deg <= 360; deg += 30) {
        lap.push_back(OnCircle(center, deg % 60 == 0 ? 90 : 130, deg));
    }
    return lap;
}

void TestStroke() {
    std::cout << "[4] traco na janela: em cima da elipse e da curva, um desfazer..." << std::endl;
    Fixture f;
    const uint64_t blank = f.Hash();
    const Vec2 center(300, 200);
    f.DrawGuide(GuideKind::Ellipse, Vec2(180, 120), Vec2(420, 280));
    assert(CanvasGuideHandler::Guide(*f.widget).Snaps());
    assert(f.Hash() == blank && f.widget->History().UndoSteps() == 0);

    f.Drag(RoughLap(center));   // doze eventos para a volta inteira
    f.widget->SetActiveTool(ToolId::Ruler);
    f.Shot(QStringLiteral("guide_ellipse"));
    f.widget->SetActiveTool(ToolId::Pen);
    const GuidePath ring = f.Path();
    const Spread lap = MeasureInk(*f.canvas, ring);
    assert(lap.painted > 0 && lap.farthest <= kPenSize / 2 + kEdgeSlackPx);
    for (double along = 0; along < ring.Length(); along += 5) {
        assert(InkAt(*f.canvas, ring.At(along)));   // a volta fecha, sem buraco
    }
    assert(f.engine.StabilizerLevel() == kHighStabilizer);   // devolvido
    assert(f.widget->History().UndoSteps() == 1);
    f.widget->Undo();
    assert(f.Hash() == blank);

    f.DrawGuide(GuideKind::Curve, Vec2(100, 300), Vec2(500, 300));
    f.widget->SetActiveTool(ToolId::Ruler);
    f.Drag({Vec2(300, 300), Vec2(300, 90)});
    f.Shot(QStringLiteral("guide_curve"));
    f.widget->SetActiveTool(ToolId::Pen);
    f.Drag({Vec2(90, 320), Vec2(200, 100), Vec2(330, 60), Vec2(460, 200), Vec2(520, 320)});
    const GuidePath curve = f.Path();
    assert(MeasureInk(*f.canvas, curve).farthest <= kPenSize / 2 + kEdgeSlackPx);
    for (double along = 5; along < curve.Length() - 5; along += 5) {
        assert(InkAt(*f.canvas, curve.At(along)));
    }
    f.widget->Undo();

    // Desligada, o traço é o de sempre, com o estabilizador de sempre.
    CanvasGuideHandler::SetKind(*f.widget, GuideKind::Off);
    Fixture plain;
    f.ms = plain.ms = 50000;
    f.Drag(RoughLap(center));
    plain.Drag(RoughLap(center));
    assert(f.Hash() == plain.Hash() && f.Hash() != blank);
}

void TestEveryoneGetsTheSamePoints() {
    std::cout << "[5] gravacao e sala repetem o traco; segurar no fim nao troca a forma..." << std::endl;
    Fixture f;
    const QTemporaryDir folder;
    const std::string session_path = folder.filePath("guide.stroke").toStdString();
    f.widget->SetRecordFilePath(session_path);

    Canvas room(f.canvas->Width(), f.canvas->Height(), 300.0);
    BrushEngine host;
    CanvasCoopHooks hooks;
    hooks.stroke_begin = [&](int, const BrushParams& params, Color32 color, const StrokePoint& first) {
        host.SetParams(params);
        host.SetActiveColor(color);
        host.SetStabilizerLevel(static_cast<int>(params.stabilizer));
        host.BeginStroke(room, first);
    };
    hooks.stroke_point = [&](const StrokePoint& point) { host.UpdateStroke(room, point); };
    hooks.stroke_end = [&](int, const auto&) { host.EndStroke(room); };
    f.widget->SetCoopEditHooks(hooks);

    f.DrawGuide(GuideKind::Ellipse, Vec2(180, 120), Vec2(420, 280));
    f.Drag(RoughLap(Vec2(300, 200)));
    const uint64_t painted = f.Hash();
    assert(TestHash::HashCanvasPixels(room) == painted);

    StrokeSession session;
    assert(LoadStrokeSession(session_path, session) && session.strokes.size() == 1);
    Canvas replayed(f.canvas->Width(), f.canvas->Height(), 300.0);
    BrushEngine player;
    assert(ReplayStrokeSession(session, replayed, player));
    assert(TestHash::HashCanvasPixels(replayed) == painted);

    // Segurar a caneta no fim: a guia já dá a forma, a automática não entra (seria outro desfazer).
    Fixture held;
    held.DrawGuide(GuideKind::Ellipse, Vec2(180, 120), Vec2(420, 280));
    held.Drag(RoughLap(Vec2(300, 200)), kDefaultAutoShapeHoldMs * 2);
    assert(held.Hash() == painted && held.widget->History().UndoSteps() == 1);
}

void TestRulerList() {
    std::cout << "[6] varias reguas: a mais proxima, o tipo da escolhida, tirar..." << std::endl;
    StrokeGuide guide;
    guide.ChooseKind(GuideKind::RulerOnLine);
    assert(guide.AwaitsRuler() && !guide.Snaps() && !guide.RulerFor(Vec2(0, 0)));
    guide.Add({.kind = GuideKind::RulerOnLine, .a = Vec2(50, 0), .b = Vec2(50, 100)});
    guide.Add({.kind = GuideKind::Ellipse, .ellipse = {Vec2(300, 300), 100, 100, 0}});
    assert(guide.kind == GuideKind::Ellipse && guide.selected == 1);
    assert(guide.RulerFor(Vec2(60, 900))->kind == GuideKind::RulerOnLine);   // a reta atravessa a folha
    assert(guide.RulerFor(Vec2(210, 300))->kind == GuideKind::Ellipse);
    GuideSnap snap;
    snap.Begin(guide, Vec2(70, 300), 6);
    assert(!snap.OnPath() && snap.Origin().x == 50);
    assert(snap.Apply(Vec2(200, 310)).x == 50);   // passar perto da elipse não troca de régua
    snap.Begin(guide, Vec2(190, 300), 6);
    assert(snap.OnPath());

    // Com a elipse escolhida, pedir uma reta não mexe em régua nenhuma: é o tipo da próxima.
    guide.ChooseKind(GuideKind::Ruler);
    assert(guide.AwaitsRuler() && guide.Snaps() && !guide.Selected());
    assert(guide.rulers[0].kind == GuideKind::RulerOnLine);
    guide.ChooseKind(GuideKind::RulerOnLine);
    assert(guide.selected == 0);
    guide.ChooseKind(GuideKind::Ruler);   // com a livre escolhida, ela vira paralela
    assert(guide.rulers[0].kind == GuideKind::Ruler && guide.selected == 0);
    guide.ChooseKind(GuideKind::Off);
    assert(!guide.Snaps() && !guide.RulerFor(Vec2(50, 50)) && guide.rulers.size() == 2);
    guide.ChooseKind(GuideKind::Ruler);
    assert(guide.selected == 0);

    guide.Remove(7);
    assert(guide.rulers.size() == 2);
    guide.Remove(0);
    assert(guide.selected == 0 && guide.kind == GuideKind::Ellipse);   // a que sobrou, com o tipo dela
    guide.RemoveAll();
    assert(!guide.Snaps() && !guide.Selected() && guide.AwaitsRuler());

    // O gesto: pegar outra a escolhe; o primeiro clique numa curva só escolhe, não cria nó.
    RulerEdit edit;
    StrokeGuide drawn;
    Gesture(edit, drawn, Vec2(0, 10), Vec2(200, 10));   // desligada: liga na régua reta
    assert(drawn.kind == GuideKind::Ruler && drawn.rulers.size() == 1);
    drawn.ChooseKind(GuideKind::Curve);
    Gesture(edit, drawn, Vec2(0, 100), Vec2(200, 100));
    assert(drawn.rulers.size() == 2 && drawn.selected == 1);
    Gesture(edit, drawn, Vec2(100, 12), Vec2(100, 32));
    assert(drawn.selected == 0 && drawn.kind == GuideKind::Ruler && drawn.rulers[0].a.y == 30);
    Gesture(edit, drawn, Vec2(50, 100), Vec2(50, 100));
    assert(drawn.selected == 1 && drawn.rulers[1].curve_nodes.size() == 3);
    Gesture(edit, drawn, Vec2(50, 100), Vec2(50, 100));
    assert(drawn.rulers[1].curve_nodes.size() == 4);
    // Excluída no meio do arraste: o resto do gesto não faz nada.
    edit.Press(drawn, Vec2(100, 30), kHit);
    assert(edit.Move(drawn, Vec2(100, 60), kSlack, false));
    drawn.RemoveAll();
    assert(!edit.Move(drawn, Vec2(100, 90), kSlack, false) && !edit.Release(drawn));
}

void TestSeveralRulersOnCanvas() {
    std::cout << "[7] na janela: cada traco igual ao feito so com a regua dele..." << std::endl;
    const Vec2 ring_a(40, 60);
    const Vec2 ring_b(240, 260);
    const Vec2 line_a(400, 50);
    const Vec2 line_b(400, 350);
    const std::vector<Vec2> near_ring = {Vec2(250, 160), Vec2(140, 280), Vec2(20, 160), Vec2(140, 40), Vec2(390, 160)};
    const std::vector<Vec2> near_line = {Vec2(420, 60), Vec2(380, 150), Vec2(245, 200), Vec2(430, 320)};
    const auto only = [](GuideKind kind, Vec2 a, Vec2 b, const std::vector<Vec2>& path) {
        Fixture f;
        f.DrawGuide(kind, a, b);
        f.ms = 50000;
        f.Drag(path);
        return f.Hash();
    };
    const uint64_t ring_only = only(GuideKind::Ellipse, ring_a, ring_b, near_ring);
    const uint64_t line_only = only(GuideKind::RulerOnLine, line_a, line_b, near_line);

    Fixture f;
    const uint64_t blank = f.Hash();
    f.DrawGuide(GuideKind::Ellipse, ring_a, ring_b);
    f.DrawGuide(GuideKind::RulerOnLine, line_a, line_b);
    f.DrawGuide(GuideKind::Curve, Vec2(450, 380), Vec2(580, 380));
    assert(CanvasGuideHandler::Guide(*f.widget).rulers.size() == 3);
    f.widget->SetActiveTool(ToolId::Ruler);
    f.Shot(QStringLiteral("guide_several"));
    f.widget->SetActiveTool(ToolId::Pen);
    assert(f.Hash() == blank && f.widget->History().UndoSteps() == 0);
    f.ms = 50000;
    f.Drag(near_ring);
    assert(f.Hash() == ring_only && f.Hash() != blank);
    f.widget->Undo();
    f.ms = 50000;
    f.Drag(near_line);
    assert(f.Hash() == line_only && f.Hash() != blank);
    f.widget->Undo();
    assert(f.Hash() == blank);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestPath();
    TestSnap();
    TestEdit();
    TestStroke();
    TestEveryoneGetsTheSamePoints();
    TestRulerList();
    TestSeveralRulersOnCanvas();
    std::cout << "[PASS] GuidePathUi: all 7 checks passed." << std::endl;
    return 0;
}
