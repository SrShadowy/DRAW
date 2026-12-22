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
#include "../src/ui/gpu/gpu_context.hpp"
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

// Quantas vezes a vista é refeita com todos os ladrilhos repintados (teste do vazamento de texturas).
constexpr int kRepaintRounds = 5;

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

    Gpu::Settings::SetTextureBytes(Gpu::Front::View, 1000);
    Gpu::Settings::SetTextureBytes(Gpu::Front::Stamp, 2000);
    assert(Gpu::Settings::TextureBytes(Gpu::Front::View) == 1000);
    assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) == 2000);
    assert(Gpu::Settings::TextureBytesInUse() == 3000);
    Gpu::Settings::SetTextureBytes(Gpu::Front::View, 0);
    Gpu::Settings::SetTextureBytes(Gpu::Front::Stamp, 0);

    Gpu::Settings::Configure(true, false);
    assert(Gpu::Settings::ViewEnabled());
    assert(CanvasGpuView::IsEnabled());   // as fachadas antigas leem o mesmo lugar
    assert(GpuDabAccelerator::IsEnabled() == EnvironmentForces(Gpu::kStampEnvironmentVariable));
    Gpu::Settings::Configure(false, true);
    assert(Gpu::Settings::StampEnabled() && GpuDabAccelerator::IsEnabled());
    assert(GpuDabAccelerator::Shared() != nullptr);
    Gpu::Settings::Configure(false, false);

    // Reconfigurar com a frente ativa preserva o estado dela, em vez de voltar para "aguardando".
    Gpu::Settings::SetViewStatus(Gpu::Backend::OpenGl, QStringLiteral("ativa"));
    Gpu::Settings::Configure(true, false);
    const Gpu::Status kept_view = Gpu::Settings::CurrentStatus();
    assert(kept_view.view == Gpu::Backend::OpenGl && kept_view.view_reason == QStringLiteral("ativa"));
    Gpu::Settings::SetStampStatus(Gpu::Backend::OpenGl, QStringLiteral("ativo"));
    Gpu::Settings::Configure(true, true);
    const Gpu::Status kept_both = Gpu::Settings::CurrentStatus();
    assert(kept_both.view == Gpu::Backend::OpenGl && kept_both.stamp == Gpu::Backend::OpenGl);
    Gpu::Settings::Configure(false, false);
    Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, QStringLiteral("desligada"));
    Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu, QStringLiteral("desligado"));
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
        // Repintar os mesmos ladrilhos não aumenta o que a vista segura: cada posição tem uma
        // textura só, que recebe a imagem nova (era uma textura nova por repintura, até 12 GB).
        const uint64_t held = status.view_texture_bytes;
        for (int round = 0; round < kRepaintRounds; ++round) {
            const CanvasGpuView::TileCache repainted = MakeTiles();   // imagens novas, chaves novas
            QImage image(kWindow, QImage::Format_ARGB32_Premultiplied);
            CanvasGpuView::BuildViewportImage(image, repainted, canvas, zoomed_out, kWindow);
            const Gpu::Status again = Gpu::Settings::CurrentStatus();
            assert(again.view == Gpu::Backend::OpenGl);
            assert(again.view_texture_bytes == held);
        }
        // O teto é único: se o carimbo já ocupa a memória toda, a vista volta ao processador.
        Gpu::Settings::SetTextureBytes(Gpu::Front::Stamp, uint64_t{1} << 50);
        const Gpu::Status refused = BuildView(zoomed_out, canvas);
        Gpu::Settings::SetTextureBytes(Gpu::Front::Stamp, 0);
        assert(refused.view == Gpu::Backend::Cpu);
        // E devolve o que segurava: sem desenhar, a vista não prende memória que o carimbo pode usar.
        assert(refused.view_texture_bytes < held);
        assert(refused.view_reason.contains(QStringLiteral("teto único")));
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
    // (A Renda é fita, que a placa não faz; os modos de pintura comuns ela já aceita.)
    status = Dab(PresetAt("builtin_lace_ribbon", 40), *canvas, gpu);
    assert(status.stamp == Gpu::Backend::Cpu);
    assert(status.stamp_reason.startsWith(QStringLiteral("fora do acelerador: ")));

    // Combinação: modo Cor sem mistura de pigmento é recusado pela mesma decisão de rota.
    status = Dab(PresetAt("builtin_pen", 40), *canvas, gpu);
    assert(status.stamp == Gpu::Backend::Cpu);
    assert(status.stamp_reason.contains(QStringLiteral("modo de pintura sem mistura de pigmento")));

    // Mistura dentro da ponta, seleção e transparência travada já vão pela placa: com OpenGL o traço
    // é aceito; sem, fica no processador com o motivo da placa.
    BrushParams with_tip_mix = oil;
    with_tip_mix.smudge_tip_mix = 0.5;
    status = Dab(with_tip_mix, *canvas, gpu);
    assert((status.stamp == Gpu::Backend::OpenGl) == has_gpu);

    canvas->GetSelection().SelectRect(RectI(10, 10, 300, 300));
    status = Dab(oil, *canvas, gpu);
    assert((status.stamp == Gpu::Backend::OpenGl) == has_gpu);
    canvas->GetSelection().Clear();

    canvas->ActiveLayer()->SetLockTransparency(true);
    status = Dab(oil, *canvas, gpu);
    assert((status.stamp == Gpu::Backend::OpenGl) == has_gpu);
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

#if QT_CONFIG(opengl)
// A conta do teto de memória de vídeo, com os números desta máquina (em MB) e os casos de borda.
void TestMemoryBudget() {
    constexpr uint64_t mb = uint64_t{1} << 20;
    // Placa de 16 GB sem ninguém usando: valem os 3/4 do total.
    assert(Gpu::MemoryBudget(16384 * mb, 16000 * mb, 0) == 12288 * mb);
    // A mesma placa com outro programa segurando metade: vale o que está livre.
    assert(Gpu::MemoryBudget(16384 * mb, 8240 * mb, 0) == 8240 * mb);
    // O que o DRAW segura não conta contra ele duas vezes: soma-se ao que está livre.
    assert(Gpu::MemoryBudget(16384 * mb, 8240 * mb, 1000 * mb) == 9240 * mb);
    // E nunca passa dos 3/4 do total, por mais que o DRAW já segure.
    assert(Gpu::MemoryBudget(16384 * mb, 8240 * mb, 20000 * mb) == 12288 * mb);
    // Integrada de 512 MB.
    assert(Gpu::MemoryBudget(512 * mb, 481 * mb, 0) == 384 * mb);
    // Depois de um traço de 200 MB na integrada: o driver ainda guarda essa memória (livre 281),
    // e o teto continua o mesmo para o traço seguinte.
    assert(Gpu::MemoryBudget(512 * mb, 281 * mb, 200 * mb) == 384 * mb);
    // Placa cheia: o teto é só o que o DRAW já tem (nada novo cabe).
    assert(Gpu::MemoryBudget(16384 * mb, 0, 300 * mb) == 300 * mb);
    // Driver que não informa a memória livre: 3/4 do total. Que não informa nada: teto fixo.
    assert(Gpu::MemoryBudget(16384 * mb, std::nullopt, 0) == 12288 * mb);
    assert(Gpu::MemoryBudget(0, std::nullopt, 0) == 1536 * mb);
    std::cout << "Teste 4: o teto de memoria de video olha o total, o livre agora e o que o DRAW ja segura. OK\n";
}
#endif

int main(int argc, char** argv) {
    QApplication app(argc, argv);
#if QT_CONFIG(opengl)
    TestMemoryBudget();
#endif
    TestSwitchesAndDefaults();
    TestViewReasons();
    TestStampReasons();
    std::cout << "GpuStatus: OK\n";
    return 0;
}
