// F64 / P1 do docs/GPU.md: um lugar só diz quem desenha cada frente (vista e carimbo) e por quê.
// O teste confere que o motivo acompanha a decisão de verdade: a vista que não entra, o pincel que
// o motor nem oferece, a simetria e a sala, e que os contadores andam quando a placa trabalha.
// Sem OpenGL na plataforma, as provas que dependem da placa conferem o motivo da recusa.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/tiles/tile.hpp"
#include "../src/render/tile_projection_cache.hpp"
#include "../src/ui/brush_gpu/gpu_dab_accelerator.hpp"
#include "../src/ui/canvas/canvas_gpu_view.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <cassert>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int kSheet = 768;
const QSize kWindow(640, 480);

bool EnvironmentForces(const char* variable) { return qEnvironmentVariableIntValue(variable) != 0; }

CanvasGpuView::TileCache MakeTiles() {
    CanvasGpuView::TileCache tiles;
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            QImage image(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
            image.fill(QColor(40 + tx * 60, 90 + ty * 50, 170));
            tiles.emplace(MakeTileKey(tx, ty), std::move(image));
        }
    }
    return tiles;
}

// Monta a vista como o cache da tela faz e devolve o estado depois.
Gpu::Status BuildView(const ViewState& view, const Canvas& canvas) {
    static const CanvasGpuView::TileCache tiles = MakeTiles();
    QImage image(kWindow, QImage::Format_ARGB32_Premultiplied);
    CanvasGpuView::BuildViewportImage(image, tiles, canvas, view, kWindow);
    return Gpu::Settings::CurrentStatus();
}

void TestSwitchesAndDefaults() {
    Gpu::Settings::Configure(false, false);
    assert(Gpu::Settings::ViewEnabled() == EnvironmentForces(Gpu::kViewEnvironmentVariable));
    assert(Gpu::Settings::StampEnabled() == EnvironmentForces(Gpu::kStampEnvironmentVariable));
    const Gpu::Status off = Gpu::Settings::CurrentStatus();
    assert(off.view == Gpu::Backend::Cpu && off.stamp == Gpu::Backend::Cpu);

    Gpu::Settings::Configure(true, false);
    assert(Gpu::Settings::ViewEnabled());
    assert(CanvasGpuView::IsEnabled());   // as fachadas antigas leem o mesmo lugar
    assert(GpuDabAccelerator::IsEnabled() == EnvironmentForces(Gpu::kStampEnvironmentVariable));
    Gpu::Settings::Configure(false, true);
    assert(Gpu::Settings::StampEnabled() && GpuDabAccelerator::IsEnabled());
    assert(GpuDabAccelerator::Shared() != nullptr);
    Gpu::Settings::Configure(false, false);
    std::cout << "Teste 1: as duas preferencias e as fachadas antigas leem o mesmo lugar. OK\n";
}

void TestViewReasons() {
    Canvas canvas(kSheet, kSheet, 300.0);
    ViewState exact;
    ViewState zoomed_out;
    zoomed_out.SetZoom(0.5);
    ViewState gray = zoomed_out;
    gray.SetGrayscaleView(true);

    if (!EnvironmentForces(Gpu::kViewEnvironmentVariable)) {
        Gpu::Settings::Configure(false, false);
        const Gpu::Status off = BuildView(zoomed_out, canvas);
        assert(off.view == Gpu::Backend::Cpu && off.view_reason == QStringLiteral("desligada"));
    }

    Gpu::Settings::Configure(true, false);
    Gpu::Status status = BuildView(exact, canvas);
    assert(status.view == Gpu::Backend::Cpu);
    assert(status.view_reason == QStringLiteral("zoom de 100% ou mais, sem giro"));
    status = BuildView(gray, canvas);
    assert(status.view == Gpu::Backend::Cpu && status.view_reason == QStringLiteral("vista em preto e branco"));
    canvas.SetPaperColor(Color32(0, 0, 0, 0));
    status = BuildView(zoomed_out, canvas);
    assert(status.view == Gpu::Backend::Cpu && status.view_reason == QStringLiteral("papel transparente"));

    canvas.SetPaperColor(Color32(255, 255, 255, 255));
    const Gpu::Status before = Gpu::Settings::CurrentStatus();
    status = BuildView(zoomed_out, canvas);
    if (status.view == Gpu::Backend::OpenGl) {
        assert(status.view_reason == QStringLiteral("ativa"));
        assert(status.view_tiles_uploaded > before.view_tiles_uploaded);   // os ladrilhos foram para a placa
        assert(status.readback_bytes > before.readback_bytes);             // e a imagem voltou
        assert(status.view_texture_bytes > 0);
    } else {
        std::cout << "  sem OpenGL: a vista ficou no processador (" << status.view_reason.toStdString() << ")\n";
        assert(!status.view_reason.isEmpty() && status.view_reason != QStringLiteral("ativa"));
    }
    Gpu::Settings::Configure(false, false);
    std::cout << "Teste 2: a vista diz por que ficou no processador e conta o que a placa moveu. OK\n";
}

// Um toque do pincel `params` com o acelerador oferecido; devolve o estado depois do traço.
Gpu::Status Dab(const BrushParams& params, Canvas& canvas, GpuDabAccelerator& gpu) {
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(Color32(220, 60, 30, 255));
    engine.SetDabAccelerator(&gpu);
    engine.BeginStroke(canvas, StrokePoint(Vec2(kSheet / 2, kSheet / 2), 1.0, 0.0, 0.0, 0.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(kSheet / 2 + 60, kSheet / 2), 1.0, 0.0, 0.0, 16.0));
    engine.EndStroke(canvas);
    return Gpu::Settings::CurrentStatus();
}

void TestStampReasons() {
    using DrawTest::HeavyStroke::PresetAt;
    Gpu::Settings::Configure(false, true);
    GpuDabAccelerator gpu;
    const BrushParams oil = PresetAt(DrawTest::HeavyStroke::kOilRealId, 120);

    const std::shared_ptr<Canvas> canvas = DrawTest::HeavyStroke::MakePaintedSheet();
    const Gpu::Status before = Gpu::Settings::CurrentStatus();
    Gpu::Status status = Dab(oil, *canvas, gpu);
    const bool has_gpu = status.stamp == Gpu::Backend::OpenGl;
    if (has_gpu) {
        assert(status.stamp_reason == QStringLiteral("ativo"));
        assert(status.stamp_tiles_uploaded > before.stamp_tiles_uploaded);
        assert(status.readback_bytes > before.readback_bytes);
        assert(status.stamp_texture_bytes > 0);
    } else {
        std::cout << "  sem OpenGL: o carimbo ficou no processador (" << status.stamp_reason.toStdString() << ")\n";
        assert(!status.stamp_reason.isEmpty() && status.stamp_reason != QStringLiteral("ativo"));
    }

    // Depois de um traço pela placa, o estado não pode continuar "ativo" no traço que não foi.
    status = Dab(PresetAt("builtin_pen", 40), *canvas, gpu);
    assert(status.stamp == Gpu::Backend::Cpu);
    assert(status.stamp_reason == QStringLiteral("fora do acelerador: pincel no modo Cor"));

    BrushParams with_tip_mix = oil;
    with_tip_mix.smudge_tip_mix = 0.5;
    status = Dab(with_tip_mix, *canvas, gpu);
    assert(status.stamp == Gpu::Backend::Cpu);
    assert(status.stamp_reason == QStringLiteral("fora do acelerador: mistura dentro da ponta"));

    canvas->GetSelection().SelectRect(RectI(10, 10, 300, 300));
    status = Dab(oil, *canvas, gpu);
    assert(status.stamp == Gpu::Backend::Cpu && status.stamp_reason == QStringLiteral("fora do acelerador: seleção ativa"));
    canvas->GetSelection().Clear();

    canvas->ActiveLayer()->SetLockTransparency(true);
    status = Dab(oil, *canvas, gpu);
    assert(status.stamp == Gpu::Backend::Cpu && status.stamp_reason == QStringLiteral("fora do acelerador: transparência travada"));
    canvas->ActiveLayer()->SetLockTransparency(false);

    // Simetria e sala são contexto de quem começa o traço: entram como requisitos que faltam.
    BrushEngine mirrored;
    mirrored.SetParams(oil);
    mirrored.SetDabAccelerator(&gpu, static_cast<DabFeatures>(DabFeature::MirroredCopies));
    mirrored.BeginStroke(*canvas, StrokePoint(Vec2(kSheet / 2, kSheet / 2), 1.0, 0.0, 0.0, 0.0));
    assert(!mirrored.IsStrokeAccelerated());
    mirrored.EndStroke(*canvas);
    status = Gpu::Settings::CurrentStatus();
    assert(status.stamp == Gpu::Backend::Cpu && status.stamp_reason == QStringLiteral("fora do acelerador: simetria ligada"));

    status = Dab(oil, *canvas, gpu);   // sem nada no caminho, volta para onde estava
    assert((status.stamp == Gpu::Backend::OpenGl) == has_gpu);
    Gpu::Settings::Configure(false, false);
    std::cout << "Teste 3: o carimbo diz por que cada traco ficou no processador. OK\n";
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestSwitchesAndDefaults();
    TestViewReasons();
    TestStampReasons();
    std::cout << "GpuStatus: OK\n";
    return 0;
}
