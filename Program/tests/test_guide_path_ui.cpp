// F41d — régua em elipse e em curva. No modelo: o caminho passa onde devia, andar por ele não corta
// por dentro nem pula para outro trecho, e o gesto desenha, estica, move e cria/tira nós. No
// CanvasWidget real, por eventos de mouse: a ferramenta Régua não toca documento nem histórico, o
// traço fica em cima da guia mesmo com poucos eventos e estabilizador alto, a gravação e a sala
// recebem os mesmos pontos, e a forma automática não entra por cima.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/stroke_session.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/renderer.hpp"
#include "../src/tools/guide_path_edit.hpp"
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
    assert(!guide.Snaps() && guide.Path().Empty());
    guide.has_ellipse = true;
    guide.ellipse = {Vec2(300, 300), 100, 100, 0};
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
    ruler.has_ruler = true;
    ruler.ruler_b = Vec2(100, 0);
    snap.Begin(ruler, Vec2(0, 50), 6);
    assert(snap.Active() && !snap.OnPath());
    (void)snap.Apply(Vec2(80, 60));
    assert(snap.Passed().empty());
}

void Gesture(GuidePathEdit& edit, StrokeGuide& guide, Vec2 from, Vec2 to, bool constrain = false) {
    edit.Press(guide, from, kHit);
    edit.Move(guide, to, kSlack, constrain);
    edit.Release(guide);
}

void TestEdit() {
    std::cout << "[3] gesto: desenhar, esticar, girar, mover, criar e tirar nos..." << std::endl;
    GuidePathEdit edit;
    StrokeGuide guide;
    guide.kind = GuideKind::Ellipse;
    Gesture(edit, guide, Vec2(10, 10), Vec2(12, 11));
    assert(!guide.has_ellipse);   // clique não desenha
    Gesture(edit, guide, Vec2(100, 100), Vec2(300, 200));
    assert(guide.has_ellipse && Distance(guide.ellipse.center, Vec2(200, 150)) < 1e-9);
    assert(guide.ellipse.radius_x == 100 && guide.ellipse.radius_y == 50);
    Gesture(edit, guide, Vec2(300, 150), Vec2(200, 290));   // a alça da direita, para baixo
    assert(std::abs(guide.ellipse.radius_x - 140) < 1e-9 && guide.ellipse.radius_y == 50);
    assert(std::abs(RadToDeg(guide.ellipse.angle_rad) - 90) < 1e-6);
    Gesture(edit, guide, Vec2(200, 150), Vec2(260, 170));   // pelo meio
    assert(Distance(guide.ellipse.center, Vec2(260, 170)) < 1e-9 && guide.ellipse.radius_y == 50);
    const Vec2 rim = guide.ellipse.At(kPi / 4);
    Gesture(edit, guide, rim, rim + Vec2(-30, 10));         // pelo contorno
    assert(Distance(guide.ellipse.center, Vec2(230, 180)) < 1e-9);
    Gesture(edit, guide, Vec2(600, 600), Vec2(700, 640), true);   // outra, com Shift: círculo
    assert(guide.ellipse.radius_x == 50 && guide.ellipse.radius_y == 50);
    assert(Distance(guide.ellipse.center, Vec2(650, 650)) < 1e-9);

    StrokeGuide curve;
    curve.kind = GuideKind::Curve;
    Gesture(edit, curve, Vec2(100, 100), Vec2(300, 100));
    assert(curve.Snaps() && curve.curve_nodes.size() == 3);
    Gesture(edit, curve, Vec2(200, 100), Vec2(200, 180));   // entorta pelo meio
    assert(Distance(curve.curve_nodes[1], Vec2(200, 180)) < 1e-9);
    const GuidePath path = curve.Path();
    const Vec2 click = path.At(path.Length() * 3 / 4);
    Gesture(edit, curve, click, click);                     // clique na linha: nó novo ali
    assert(curve.curve_nodes.size() == 4 && Distance(curve.curve_nodes[2], click) < kOnPathPx);
    Gesture(edit, curve, click, click);                     // clique nele: sai
    assert(curve.curve_nodes.size() == 3 && Distance(curve.curve_nodes[1], Vec2(200, 180)) < 1e-9);
    Gesture(edit, curve, Vec2(100, 100), Vec2(100, 100));   // a ponta não sai
    assert(curve.curve_nodes.size() == 3);
    Gesture(edit, curve, click, click + Vec2(15, 25));      // pelo corpo: todos andam
    assert(Distance(curve.curve_nodes[0], Vec2(115, 125)) < 1e-9);
    assert(Distance(curve.curve_nodes[2], Vec2(315, 125)) < 1e-9);

    // O tipo muda no meio do arraste: nada é mexido.
    edit.Press(curve, curve.curve_nodes[1], kHit);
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

    [[nodiscard]] GuidePath Path() const { return CanvasGuideHandler::Guide(*widget).Path(); }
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

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestPath();
    TestSnap();
    TestEdit();
    TestStroke();
    TestEveryoneGetsTheSamePoints();
    std::cout << "[PASS] GuidePathUi: all 5 checks passed." << std::endl;
    return 0;
}
