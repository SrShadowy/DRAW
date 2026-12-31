// Soltar a caneta num traço gigante com a camada na placa (F64): os pixels voltam aos ladrilhos em
// passos, com a janela livre, e o traço fecha quando chegam (CanvasStrokeLanding). O que tem de valer:
// o documento é idêntico ao de quem espera tudo de uma vez, o traço é um passo de desfazer só, e quem
// age logo depois de soltar (desfazer, outro traço, outra transação) encontra o traço pronto.
// Sem OpenGL na plataforma não há pouso, e o teste é pulado.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/canvas/canvas_stroke_landing.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/gpu/gpu_dab_accelerator.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include "heavy_stroke_scene.hpp"
#include "ignore_desktop_input.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QWindow>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int kSheet = 4096;       // 16 × 16 ladrilhos
constexpr int kWindowSide = 800;
// Só a pegada já passa, com folga, dos ladrilhos que fazem o soltar esperar em passos (kMinTilesToLand).
// Menor, dependia do rastro ainda não ter voltado, e com a máquina ocupada ele volta durante o traço.
constexpr double kBrushPx = 3000;
constexpr int kEvents = 14;
constexpr int kWaitMs = 10000;
constexpr int kSliceMs = 10;
constexpr int kMaxScreenDiff = 6;  // o mesmo teto de GpuResidentUi, vista filtrada
constexpr double kMaxOutliers = 0.01;

std::shared_ptr<Canvas> MakeSheet() {
    auto canvas = std::make_shared<Canvas>(kSheet, kSheet, 300.0);
    Layer* layer = canvas->ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            Color32* data = layer->Grid().GetOrCreateTile(tx, ty)->Data();
            for (int i = 0; i < Tile::PIXEL_COUNT; ++i) {
                data[i] = Color32(static_cast<uint8_t>(40 + tx * 12), static_cast<uint8_t>(60 + ty * 11),
                                  static_cast<uint8_t>((i / Tile::SIZE + i) % 200), 255);
            }
        }
    }
    layer->BumpRevision();
    return canvas;
}

struct Desk {
    std::shared_ptr<Canvas> canvas = MakeSheet();
    BrushEngine engine;
    Renderer renderer;
    DrawTest::IgnoreDesktopInput ignore_desktop_input;   // antes do canvas: vive mais que ele
    CanvasWidget widget{canvas, engine, renderer};

    Desk() {
        widget.resize(kWindowSide, kWindowSide);
        widget.show();
        for (int waited = 0; waited < kWaitMs && !(widget.windowHandle() && widget.windowHandle()->isExposed());
             waited += kSliceMs) {
            DrawTest::PumpEventsFor(kSliceMs);
        }
        widget.SetActiveTool(ToolId::Pen);
        widget.installEventFilter(&ignore_desktop_input);
        engine.SetParams(DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, kBrushPx));
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        widget.SetZoom(static_cast<float>(kWindowSide) / kSheet);
        widget.RecompositeAll();
        QApplication::processEvents();
    }

    void Send(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(&widget, &event);
    }

    // Vai e volta: na volta, risca de novo ladrilhos que já podiam ter sido devolvidos.
    static QPointF PointAt(int i, double y) {
        const double t = static_cast<double>(i) / kEvents;
        const double there_and_back = t < 0.5 ? 2 * t : 2 - 2 * t;
        return QPointF(kWindowSide * (0.15 + 0.7 * there_and_back), kWindowSide * (y + 0.2 * t));
    }

    void Draw(double y) {
        Send(QEvent::MouseButtonPress, PointAt(0, y), Qt::LeftButton);
        for (int i = 1; i <= kEvents; ++i) {
            Send(QEvent::MouseMove, PointAt(i, y), Qt::LeftButton);
            QApplication::processEvents();
        }
    }

    void Release(double y) { Send(QEvent::MouseButtonRelease, PointAt(kEvents, y), Qt::NoButton); }

    [[nodiscard]] bool Landing() const { return CanvasStrokeLanding::Active(widget); }
    void WaitLanding() {
        for (int waited = 0; waited < kWaitMs && Landing(); waited += kSliceMs) {
            DrawTest::PumpEventsFor(kSliceMs);
        }
        assert(!Landing());
        assert(!engine.IsInStroke());
    }
    [[nodiscard]] uint64_t Hash() const { return TestHash::HashCanvasPixels(*canvas); }
    [[nodiscard]] size_t Steps() { return widget.History().UndoSteps(); }
    [[nodiscard]] QImage Screen() { return widget.grab().toImage().convertToFormat(QImage::Format_RGB32); }
};

double ShareOver(const QImage& a, const QImage& b) {
    assert(a.size() == b.size());
    long long over = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            const QRgb pa = a.pixel(x, y);
            const QRgb pb = b.pixel(x, y);
            const int delta = std::max({std::abs(qRed(pa) - qRed(pb)), std::abs(qGreen(pa) - qGreen(pb)),
                                        std::abs(qBlue(pa) - qBlue(pb))});
            over += delta > kMaxScreenDiff ? 1 : 0;
        }
    }
    return static_cast<double>(over) / (static_cast<double>(a.width()) * a.height());
}

// Traço no motor, sem janela: devolvendo os pixels a cada passo, ou com a camada residente (que
// devolve durante o traço o que o pincel deixou para trás). O documento tem de ser o mesmo.
uint64_t EngineStroke(GpuDabAccelerator& gpu, bool resident, size_t* away, size_t* touched) {
    const std::shared_ptr<Canvas> canvas = MakeSheet();
    gpu.PrepareResident(resident ? canvas->ActiveLayer() : nullptr);
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, 700));
    engine.SetActiveColor(Color32(230, 40, 40, 255));
    engine.SetDabAccelerator(&gpu);
    const auto at = [](int i) {
        const double t = i / 60.0;
        return StrokePoint(Vec2(kSheet * (0.5 + 0.4 * std::sin(t * 12)), kSheet * (0.1 + 0.8 * t)), 1.0, 0, 0, i * 8.0);
    };
    engine.BeginStroke(*canvas, at(0));
    if (!engine.IsStrokeAccelerated()) {
        return 0;
    }
    for (int i = 1; i <= 60; ++i) {
        engine.UpdateStroke(*canvas, at(i));
        if (i % 10 == 0) {
            DrawTest::PumpEventsFor(kSliceMs);   // tempo para a placa entregar os blocos
        }
    }
    *away = gpu.TilesAway();
    *touched = engine.StrokeOldTiles().size();
    engine.EndStroke(*canvas);
    return TestHash::HashCanvasPixels(*canvas);
}

bool TestTilesComeHomeDuringStroke() {
    GpuDabAccelerator gpu;
    size_t away = 0;
    size_t touched = 0;
    const uint64_t step_by_step = EngineStroke(gpu, false, &away, &touched);
    if (step_by_step == 0) {
        return false;
    }
    const uint64_t resident = EngineStroke(gpu, true, &away, &touched);
    assert(resident == step_by_step);
    assert(away < touched);
    std::cout << "Teste 1: no fim do traco faltavam " << away << " de " << touched
              << " ladrilhos, e o documento e o mesmo. OK\n";
    return true;
}

void TestLandingClosesTheStroke(uint64_t* landed_hash) {
    Desk desk;
    const uint64_t before = desk.Hash();
    desk.Draw(0.4);
    desk.Release(0.4);
    assert(desk.Landing());
    assert(CanvasStrokeHandler::StrokeBusy(desk.widget));   // o salvamento automático espera
    assert(desk.Steps() == 0);
    const QImage during = desk.Screen();
    // A mão passeando não é traço: nem risca, nem fecha.
    if (desk.Landing()) {
        desk.Send(QEvent::MouseMove, QPointF(20, 20), Qt::NoButton);
    }
    desk.WaitLanding();
    QApplication::processEvents();
    assert(desk.Steps() == 1);
    const double over = ShareOver(during, desk.Screen());
    assert(over <= kMaxOutliers);
    *landed_hash = desk.Hash();
    assert(*landed_hash != before);
    desk.widget.Undo();
    assert(desk.Hash() == before);
    desk.widget.Redo();
    assert(desk.Hash() == *landed_hash);
    std::cout << "Teste 2: o traco fecha sozinho, um passo de desfazer, e a tela nao muda (" << over * 100
              << "% dos pixels). OK\n";
}

void TestActingRightAfterRelease(uint64_t landed_hash) {
    {
        Desk desk;
        const uint64_t before = desk.Hash();
        desk.Draw(0.4);
        desk.Release(0.4);
        assert(desk.Landing());
        desk.widget.Undo();
        assert(!desk.Landing() && desk.Hash() == before);
        desk.widget.Redo();
        assert(desk.Hash() == landed_hash);   // sem esperar, o mesmo documento
    }
    {
        Desk desk;
        desk.Draw(0.4);
        desk.Release(0.4);
        assert(desk.Landing());
        const DocumentTransaction other(*desk.canvas, desk.widget.History(), "outra");
        assert(!desk.Landing() && desk.Steps() == 1 && desk.Hash() == landed_hash);
    }
    uint64_t waited = 0;
    uint64_t chained = 0;
    for (const bool wait : {true, false}) {
        Desk desk;
        desk.Draw(0.4);
        desk.Release(0.4);
        if (wait) {
            desk.WaitLanding();
        }
        desk.Draw(0.6);
        assert(desk.Steps() == 1);   // o primeiro fechou antes de o segundo começar
        desk.Release(0.6);
        desk.WaitLanding();
        assert(desk.Steps() == 2);
        (wait ? waited : chained) = desk.Hash();
    }
    assert(waited == chained);
    std::cout << "Teste 3: desfazer, outra transacao e outro traco logo ao soltar encontram o traco pronto. OK\n";
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    Gpu::Settings::Configure(false, true);
    if (!TestTilesComeHomeDuringStroke()) {
        std::cout << "GpuStrokeLanding: pulado (sem OpenGL)\n";
        return 0;
    }
    for (const bool view_on_gpu : {false, true}) {
        Gpu::Settings::Configure(view_on_gpu, true);
        uint64_t landed_hash = 0;
        TestLandingClosesTheStroke(&landed_hash);
        TestActingRightAfterRelease(landed_hash);
    }
    Gpu::Settings::Configure(false, false);
    std::cout << "GpuStrokeLanding: OK\n";
    return 0;
}
