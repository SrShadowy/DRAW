// Contorno de pasta (F53) ao riscar: a borda em volta do que foi pintado também muda. A tela durante
// e depois do traço tem que ser igual a recompor tudo do zero, sem borda velha cortada reta na
// fronteira do trecho pintado ou do ladrilho.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/group_outline.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_dirty_tiles.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

constexpr int kCanvasPx = 700;   // 3×3 ladrilhos: o traço cruza emendas
constexpr int kWidgetW = 480;
constexpr int kWidgetH = 360;
constexpr int kStrokeSteps = 10;
constexpr double kBorderWidthPx = 10;
constexpr double kBrushSizePx = 24;

void SendMouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

BrushParams PenParams() {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& preset : presets) {
        if (preset.id == "builtin_pen") {
            BrushParams params = preset.params;
            params.size = kBrushSizePx;
            return params;
        }
    }
    assert(false && "preset padrão não encontrado");
    return BrushParams{};
}

// Pasta com contorno preto e uma camada dentro dela, ativa (é onde o traço pinta).
std::shared_ptr<Canvas> MakeOutlinedDocument() {
    auto canvas = std::make_shared<Canvas>(kCanvasPx, kCanvasPx, 300.0);
    canvas->ClearLayers();
    LayerPtr folder = canvas->AddFolder("Grupo");
    LayerPtr child = canvas->AddLayer("Linha", LayerType::Raster);
    child->SetParentFolderId(folder->Id());
    folder->Border().SetEnabled(true);
    folder->Border().SetWidthPx(kBorderWidthPx);
    folder->Border().SetColor(Color32(0, 0, 0, 255));
    canvas->SetActiveLayerIndex(static_cast<size_t>(canvas->FindLayerIndexById(child->Id())));
    return canvas;
}

QPointF StrokePoint01(double t) {
    constexpr double kWave = 40.0;
    constexpr double kWaveTurns = 5.0;
    const QPointF from(kWidgetW * 0.15, kWidgetH * 0.2);
    const QPointF to(kWidgetW * 0.85, kWidgetH * 0.8);
    return from + (to - from) * t + QPointF(0.0, kWave * std::sin(t * kWaveTurns));
}

QImage Shown(CanvasWidget& widget) {
    return widget.grab().toImage().convertToFormat(QImage::Format_RGB32);
}

// Teste 1: o trecho sujo cresce pelo alcance do contorno e marca os ladrilhos vizinhos.
void TestDirtyGrowReachesNeighbourTiles() {
    PendingDirtyTiles pending;
    const RectI dab(Tile::SIZE - 4, 10, Tile::SIZE, 20);   // encostado na borda direita do ladrilho 0
    pending.MarkRects({{0, 0}}, {dab});
    const RectI grown = pending.Grow(8, kCanvasPx, kCanvasPx);
    assert(grown.x0 == dab.x0 - 8 && grown.x1 == dab.x1 + 8 && grown.y0 == 2 && grown.y1 == 28);
    assert(pending.Entries().count({0, 0}) == 1 && pending.Entries().count({1, 0}) == 1);
    assert(pending.Entries().at({1, 0}).x1 == Tile::SIZE + 8);

    PendingDirtyTiles untouched;
    untouched.MarkRects({{0, 0}}, {dab});
    assert(untouched.Grow(0, kCanvasPx, kCanvasPx).IsEmpty());
    assert(untouched.Entries().size() == 1 && untouched.Entries().at({0, 0}).x0 == dab.x0);

    const auto canvas = MakeOutlinedDocument();
    assert(CanvasOutlineReachPx(*canvas) == GroupOutlineReachPx(canvas->GetLayer(0)->Border()));
    assert(CanvasOutlineReachPx(*canvas) > static_cast<int32_t>(kBorderWidthPx));
    canvas->GetLayer(0)->SetVisible(false);
    assert(CanvasOutlineReachPx(*canvas) == 0);
    std::cout << "Teste 1: trecho sujo cresce pelo alcance do contorno. OK" << std::endl;
}

// Teste 2: riscando dentro da pasta com contorno, cada passo e o fim do traço mostram o mesmo que
// recompor tudo do zero, em zoom 100% e ampliado.
void TestStrokeMatchesFullRecomposite() {
    const float zooms[] = {1.0f, 2.0f};
    for (float zoom : zooms) {
        BrushEngine engine;
        Renderer renderer{2};
        CanvasWidget widget(MakeOutlinedDocument(), engine, renderer);
        widget.resize(kWidgetW, kWidgetH);
        widget.show();
        QApplication::processEvents();
        widget.SetActiveTool(ToolId::Pen);
        engine.SetParams(PenParams());
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(255, 140, 30, 255));
        widget.SetZoom(zoom);
        widget.RecompositeAll();
        QApplication::processEvents();

        SendMouse(widget, QEvent::MouseButtonPress, StrokePoint01(0.0), Qt::LeftButton);
        QApplication::processEvents();
        for (int i = 1; i <= kStrokeSteps; ++i) {
            SendMouse(widget, QEvent::MouseMove, StrokePoint01(static_cast<double>(i) / kStrokeSteps),
                      Qt::LeftButton);
            QApplication::processEvents();
        }
        SendMouse(widget, QEvent::MouseButtonRelease, StrokePoint01(1.0), Qt::NoButton);
        QApplication::processEvents();
        widget.SetActiveTool(ToolId::Hand);   // sem o círculo do pincel por cima
        QApplication::processEvents();
        const QImage incremental = Shown(widget);
        widget.RecompositeAll();
        QApplication::processEvents();
        assert(incremental == Shown(widget));
    }
    std::cout << "Teste 2: traço com contorno igual a recompor tudo, em 100% e 200%. OK" << std::endl;
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestDirtyGrowReachesNeighbourTiles();
    TestStrokeMatchesFullRecomposite();
    std::cout << "GroupOutlineRepaint: todos os testes passaram." << std::endl;
    return 0;
}
