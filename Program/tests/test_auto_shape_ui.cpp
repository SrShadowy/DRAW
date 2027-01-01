// F26 — forma automática no CanvasWidget real: segurar no fim troca o traço pela forma (com o tempo dos
// eventos), um Ctrl+Z devolve o traço livre, outro apaga; soltar rápido, opção desligada ou rabisco
// não trocam nada.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"

#include <QApplication>
#include <QEventLoop>
#include <QKeyEvent>
#include <QTimer>
#include <QMouseEvent>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numbers>
#include <vector>

using namespace Draw;

namespace {

const Color32 kInk(20, 20, 20, 255);
const Vec2 kCenter(200, 150);
constexpr double kRadius = 80;
constexpr double kBumpDeg = 90;      // onde a mão "escapou" para fora
constexpr double kBumpPx = 10;
constexpr double kStartMs = 1000;
constexpr double kHeldMs = kDefaultAutoShapeHoldMs + 200;   // mais que o tempo de segurar
constexpr double kMoveMs = 8;

uint64_t Hash(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ull;
    const SparseGrid& grid = canvas.GetLayer(0)->Grid();
    for (int y = 0; y < canvas.Height(); ++y) {
        for (int x = 0; x < canvas.Width(); ++x) {
            const Color32 c = grid.GetPixel(x, y);
            h = (h ^ ((uint32_t(c.r) << 24) | (uint32_t(c.g) << 16) | (uint32_t(c.b) << 8) | c.a)) * 1099511628211ull;
        }
    }
    return h;
}

// Círculo à mão (uma volta e um pouco), com uma "barriga" para fora perto de 90°.
std::vector<Vec2> HandCircle() {
    std::vector<Vec2> pts;
    for (int i = 0; i <= 100; ++i) {
        const double deg = 3.7 * i;
        const double t = deg * std::numbers::pi / 180;
        const double bump = std::abs(deg - kBumpDeg) < 8 ? kBumpPx : 0;
        pts.emplace_back(kCenter.x + (kRadius + bump) * std::cos(t), kCenter.y + (kRadius + bump) * std::sin(t));
    }
    return pts;
}

std::vector<Vec2> Scribble() {
    std::vector<Vec2> pts;
    for (int i = 0; i < 40; ++i) {
        pts.emplace_back(100 + i * 5.0, 100 + ((i * 37) % 60));
    }
    return pts;
}

struct Fixture {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(400, 300, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;

    explicit Fixture(bool enabled, int hold_ms = kDefaultAutoShapeHoldMs) {
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(800, 600);
        widget->show();
        QApplication::processEvents();
        widget->SetActiveTool(ToolId::Pen);
        BrushParams params = engine.Params();
        params.size = 4;
        engine.SetParams(params);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(kInk);
        AutoShapeSettings settings;
        settings.enabled = enabled;
        settings.hold_ms = hold_ms;
        widget->SetAutoShapeSettings(settings);
    }

    void Send(QEvent::Type type, Vec2 c, Qt::MouseButtons buttons, double ms) {
        const Vec2 s = widget->CanvasToScreen(c, Vec2(widget->width() * 0.5, widget->height() * 0.5));
        const QPointF p(s.x, s.y);
        QMouseEvent ev(type, p, p, Qt::LeftButton, buttons, Qt::NoModifier);
        ev.setTimestamp(static_cast<quint64>(ms));
        QApplication::sendEvent(widget.get(), &ev);
        if (type == QEvent::MouseButtonRelease) {
            CanvasStrokeHandler::SettlePendingStroke(*widget);   // máquina ocupada: a forma pode sair em fatias
        }
    }

    // Desenha o caminho e solta `hold_ms` depois de chegar ao último ponto (sem mexer).
    void Draw(const std::vector<Vec2>& path, double hold_ms) {
        double ms = kStartMs;
        Send(QEvent::MouseButtonPress, path.front(), Qt::LeftButton, ms);
        for (size_t i = 1; i < path.size(); ++i) {
            ms += kMoveMs;
            Send(QEvent::MouseMove, path[i], Qt::LeftButton, ms);
        }
        Send(QEvent::MouseButtonRelease, path.back(), Qt::NoButton, ms + hold_ms);
        QApplication::processEvents();
    }

    // Desenha sem soltar (devolve o timestamp do último movimento).
    double DrawHolding(const std::vector<Vec2>& path) {
        double ms = kStartMs;
        Send(QEvent::MouseButtonPress, path.front(), Qt::LeftButton, ms);
        for (size_t i = 1; i < path.size(); ++i) {
            ms += kMoveMs;
            Send(QEvent::MouseMove, path[i], Qt::LeftButton, ms);
        }
        return ms;
    }

    QString Notice() const {
        const CanvasBusyOverlay* overlay = widget->BusyOverlay();
        return (overlay && overlay->isVisible()) ? overlay->Text() : QString();
    }

    bool Inked(Vec2 p) const {
        return canvas->GetLayer(0)->Grid().GetPixel(static_cast<int>(p.x), static_cast<int>(p.y)).a > 0;
    }
};

Vec2 OnCircle(double deg, double r) {
    const double t = deg * std::numbers::pi / 180;
    return kCenter + Vec2(r * std::cos(t), r * std::sin(t));
}

uint64_t FreehandHash() {
    Fixture f(true);
    f.Draw(HandCircle(), 50);   // soltou rápido: continua livre
    assert(f.widget->History().CanUndo());
    f.widget->Undo();
    assert(!f.widget->History().CanUndo());   // um passo só
    f.widget->Redo();
    return Hash(*f.canvas);
}

void TestHoldMakesCircle(uint64_t freehand) {
    std::cout << "[1] segurar no fim troca o traco pelo circulo; Ctrl+Z volta o livre\n";
    Fixture f(true);
    const uint64_t empty = Hash(*f.canvas);
    f.Draw(HandCircle(), kHeldMs);
    assert(Hash(*f.canvas) != freehand);
    assert(!f.Inked(OnCircle(kBumpDeg, kRadius + kBumpPx)));   // a barriga sumiu
    for (double deg : {0.0, 45.0, 135.0, 225.0, 315.0}) {
        // Raio ajustado ≈ média dos pontos (a barriga puxa um pouco): a linha passa perto de 80 px.
        bool hit = false;
        for (double r = kRadius - 3; r <= kRadius + 4; r += 1) {
            hit = hit || f.Inked(OnCircle(deg, r));
        }
        assert(hit);
    }
    f.widget->Undo();
    assert(Hash(*f.canvas) == freehand);   // 1º Ctrl+Z: o traço livre, igual pixel a pixel
    f.widget->Undo();
    assert(Hash(*f.canvas) == empty && !f.widget->History().CanUndo());
    f.widget->Redo();
    f.widget->Redo();
    assert(!f.Inked(OnCircle(kBumpDeg, kRadius + kBumpPx)));   // refazer volta a forma
}

// F25: pintando na máscara a forma sai nela; os pixels da camada nem são tocados.
void TestShapeOnMask() {
    std::cout << "[6] na mascara: a forma esconde no lugar do traco livre\n";
    Fixture f(true);
    Layer& layer = *f.canvas->GetLayer(0);
    layer.Grid().SetPixel(5, 5, kInk);
    layer.EnableMask();
    layer.SetMaskPaintTarget(true);
    f.engine.SetActiveColor(Color32(0, 0, 0, 255));
    const uint64_t pixels = Hash(*f.canvas);
    const auto hidden_near = [&layer](double deg, double radius) {
        bool hit = false;
        for (double r = radius - 3; r <= radius + 4; r += 1) {
            const Vec2 p = OnCircle(deg, r);
            hit = hit || layer.MaskGrid().GetPixel(static_cast<int>(p.x), static_cast<int>(p.y)).a > 0;
        }
        return hit;
    };
    const Vec2 bump = OnCircle(kBumpDeg, kRadius + kBumpPx);
    const auto bump_hidden = [&]() {
        return layer.MaskGrid().GetPixel(static_cast<int>(bump.x), static_cast<int>(bump.y)).a > 0;
    };

    f.Draw(HandCircle(), kHeldMs);
    assert(!bump_hidden() && hidden_near(45, kRadius) && hidden_near(225, kRadius));
    assert(Hash(*f.canvas) == pixels);
    f.widget->Undo();
    assert(bump_hidden());   // 1º Ctrl+Z: o traço livre
    f.widget->Undo();
    assert(layer.MaskGrid().ActiveTileCount() == 0 && !f.widget->History().CanUndo());
    f.widget->Redo();
    f.widget->Redo();
    assert(!bump_hidden() && hidden_near(45, kRadius) && Hash(*f.canvas) == pixels);
}

void TestNoChange(uint64_t freehand) {
    std::cout << "[2] desligado ou rabisco: nada muda\n";
    Fixture off(false);
    off.Draw(HandCircle(), kHeldMs);
    assert(Hash(*off.canvas) == freehand);

    Fixture scribble(true);
    scribble.Draw(Scribble(), kHeldMs);
    scribble.widget->Undo();
    assert(!scribble.widget->History().CanUndo());   // só o traço, sem "Forma Automática"
}

// Espera de verdade (os avisos usam timer: só mostram; quem decide é o timestamp dos eventos).
void WaitMs(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void TestOverlayHints() {
    std::cout << "[3] avisos: identificando, solte para aplicar, aplicado\n";
    constexpr int kHold = kMinAutoShapeHoldMs;
    Fixture f(true, kHold);
    const double last = f.DrawHolding(HandCircle());
    assert(f.Notice().isEmpty());
    WaitMs(kHold / 2 + 60);
    assert(f.Notice() == "Identificando forma...");
    WaitMs(kHold / 2 + 60);
    assert(f.Notice().startsWith(QString::fromUtf8("Círculo")));
    f.Send(QEvent::MouseButtonRelease, HandCircle().back(), Qt::NoButton, last + kHold + 100);
    QApplication::processEvents();
    assert(f.Notice() == QString::fromUtf8("Aplicado: Círculo"));

    // Mexeu depois do aviso: o aviso some (e a contagem recomeça).
    Fixture moved(true, kHold);
    const double t = moved.DrawHolding(HandCircle());
    WaitMs(kHold / 2 + 60);
    assert(moved.Notice() == "Identificando forma...");
    moved.Send(QEvent::MouseMove, Vec2(30, 30), Qt::LeftButton, t + kMoveMs);
    QApplication::processEvents();
    assert(moved.Notice().isEmpty());
    moved.Send(QEvent::MouseButtonRelease, Vec2(30, 30), Qt::NoButton, t + 2 * kMoveMs);

    // Desligado: nenhum aviso.
    Fixture off(false, kHold);
    off.DrawHolding(HandCircle());
    WaitMs(kHold + 100);
    assert(off.Notice().isEmpty());
}

// Risca o círculo, espera a forma aparecer e devolve o instante do último movimento.
double HoldUntilShape(Fixture& f) {
    const double last = f.DrawHolding(HandCircle());
    WaitMs(kMinAutoShapeHoldMs + 120);
    assert(f.Notice().contains("mova para ajustar"));
    return last + kMinAutoShapeHoldMs + 120;
}

// O traço à mão com a caneta parada de verdade pelo mesmo tempo (o motor segue assentando a ponta).
uint64_t HeldFreehandHash() {
    Fixture f(false);
    const double last = f.DrawHolding(HandCircle());
    WaitMs(kMinAutoShapeHoldMs + 120);
    f.Send(QEvent::MouseButtonRelease, HandCircle().back(), Qt::NoButton, last + kMinAutoShapeHoldMs + 120);
    return Hash(*f.canvas);
}

void TestAdjust() {
    std::cout << "[4] com a caneta encostada: mover estica, soltar aplica, Esc fica com o traço\n";
    constexpr int kHold = kMinAutoShapeHoldMs;
    const Vec2 pen = HandCircle().back();   // do lado direito, um pouco abaixo do centro
    const uint64_t freehand = HeldFreehandHash();
    uint64_t plain = 0;
    {
        Fixture f(true, kHold);   // o de sempre, sem esperar a forma aparecer
        f.Draw(HandCircle(), kHold + 120);
        plain = Hash(*f.canvas);
    }
    {
        Fixture f(true, kHold);   // tremer e soltar: os mesmos pixels
        const double t = HoldUntilShape(f);
        f.Send(QEvent::MouseButtonRelease, pen, Qt::NoButton, t);
        assert(Hash(*f.canvas) == plain && plain != freehand);
    }
    {
        Fixture f(true, kHold);
        const uint64_t empty = Hash(*f.canvas);
        double t = HoldUntilShape(f);
        for (int i = 2; i <= 10; ++i) {   // o 1º passo já sai do raio de tremor
            f.Send(QEvent::MouseMove, pen + Vec2(4 * i, 0), Qt::LeftButton, t += kMoveMs);
        }
        if (const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS"); !folder.isEmpty()) {
            f.widget->grab().save(folder + "/forma_ajustando.png");
        }
        f.Send(QEvent::MouseButtonRelease, pen + Vec2(40, 0), Qt::NoButton, t += kMoveMs);
        const auto hit = [&](Vec2 at, Vec2 step) {
            for (int i = -4; i <= 4; ++i) {
                if (f.Inked(at + step * i)) {
                    return true;
                }
            }
            return false;
        };
        assert(hit(kCenter + Vec2(kRadius + 40, 0), Vec2(1, 0)) && hit(kCenter - Vec2(kRadius + 40, 0), Vec2(1, 0)));
        assert(hit(kCenter + Vec2(0, kRadius), Vec2(0, 1)));   // a altura ficou
        assert(!hit(kCenter - Vec2(kRadius, 0), Vec2(1, 0)));  // e o círculo antigo saiu
        QApplication::processEvents();
        assert(f.Notice() == QString::fromUtf8("Aplicado: Elipse"));
        f.widget->Undo();
        assert(Hash(*f.canvas) == freehand);   // o ajuste não riscou nada no traço à mão
        f.widget->Undo();
        assert(Hash(*f.canvas) == empty && !f.widget->History().CanUndo());
        f.Draw(Scribble(), 50);   // o traço seguinte não herda a forma
        assert(f.Inked(Scribble()[10]));
    }
    {
        Fixture f(true, kHold);
        const double t = HoldUntilShape(f);
        f.Send(QEvent::MouseMove, pen + Vec2(40, 0), Qt::LeftButton, t + kMoveMs);
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(f.widget.get(), &esc);
        assert(f.Notice().isEmpty());
        f.Send(QEvent::MouseMove, pen + Vec2(60, 0), Qt::LeftButton, t + 2 * kMoveMs);
        f.Send(QEvent::MouseButtonRelease, pen + Vec2(60, 0), Qt::NoButton, t + 3 * kMoveMs);
        assert(Hash(*f.canvas) == freehand);
        f.widget->Undo();
        assert(!f.widget->History().CanUndo());
    }
}

// Retângulo à mão, com tremor de 1 px, fechando onde começou.
std::vector<Vec2> HandRectangle() {
    const Vec2 corners[] = {{110, 90}, {290, 90}, {290, 210}, {110, 210}, {110, 90}};
    std::vector<Vec2> pts;
    for (size_t side = 0; side + 1 < std::size(corners); ++side) {
        for (int i = 0; i < 30; ++i) {
            const double shake = (i * 7 % 5) / 2.0 - 1;
            pts.push_back(corners[side] + (corners[side + 1] - corners[side]) * (i / 30.0) + Vec2(shake, -shake));
        }
    }
    pts.push_back(corners[0]);
    return pts;
}

// Quanta tinta (soma de alfa) passa da linha dos lados: perto do canto não pode haver mais que no meio.
int InkBeyondSides(const Canvas& canvas) {
    const auto alpha = [&](bool swap, int along, int across) {
        return static_cast<int>(canvas.GetLayer(0)->Grid().GetPixel(swap ? across : along, swap ? along : across).a);
    };
    int beyond = 0;
    for (const bool swap : {false, true}) {
        const int length = swap ? canvas.Height() : canvas.Width();
        const int depth = swap ? canvas.Width() : canvas.Height();
        const int middle = length / 2;
        for (const bool far_side : {false, true}) {
            const auto line = [&](int i) { return far_side ? depth - 1 - i : i; };
            int edge = 0;
            while (edge < depth && alpha(swap, middle, line(edge)) < 128) {
                ++edge;
            }
            for (int i = 0; i < edge; ++i) {
                const int on_side = alpha(swap, middle, line(i));
                for (int along = 0; along < length; ++along) {
                    beyond += std::max(0, alpha(swap, along, line(i)) - on_side - 2);   // 2 em 255 não se vê
                }
            }
        }
    }
    return beyond;
}

void TestCleanCorners() {
    std::cout << "[5] cantos do retângulo sem ressalto, também depois de esticar\n";
    constexpr int kHold = kMinAutoShapeHoldMs;
    int beyond = 0;
    {
        Fixture f(true, kHold);
        f.Draw(HandRectangle(), kHold + 120);
        QApplication::processEvents();
        assert(f.Notice() == QString::fromUtf8("Aplicado: Retângulo"));
        beyond = InkBeyondSides(*f.canvas);
    }
    int stretched = 0;
    {
        Fixture f(true, kHold);
        double t = f.DrawHolding(HandRectangle());
        WaitMs(kHold + 120);
        const Vec2 pen = HandRectangle().back();
        f.Send(QEvent::MouseMove, pen + Vec2(-30, -25), Qt::LeftButton, t += kMoveMs);
        f.Send(QEvent::MouseButtonRelease, pen + Vec2(-30, -25), Qt::NoButton, t += kMoveMs);
        stretched = InkBeyondSides(*f.canvas);
    }
    std::cout << "    tinta além dos lados: " << beyond << ", esticado: " << stretched << std::endl;
    assert(beyond == 0 && stretched == 0);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const uint64_t freehand = FreehandHash();
    TestHoldMakesCircle(freehand);
    TestNoChange(freehand);
    TestOverlayHints();
    TestAdjust();
    TestCleanCorners();
    TestShapeOnMask();
    std::cout << "OK\n";
    return 0;
}
