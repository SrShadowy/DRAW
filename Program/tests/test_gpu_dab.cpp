// F64d (BETA): o carimbo do dedo com mistura pela placa de vídeo contra o do processador.
// O resultado não é igual bit a bit (ponto flutuante de 32 bits, funções exatas no lugar das
// tabelas), então a comparação é por tolerância: diferença média e máxima por canal. O que é exato:
// a placa repetida dá sempre o mesmo documento, e um pincel que o acelerador não aceita sai igual
// ao de sempre. Sem OpenGL na plataforma o teste confere só essa última parte.
#include "../src/ui/gpu/gpu_context.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/brush_gpu/gpu_dab_accelerator.hpp"
#include "../src/ui/brush_gpu/gpu_dab_blur_shader.hpp"
#include "../src/ui/brush_gpu/gpu_dab_paint_shader.hpp"
#include "../src/ui/brush_gpu/gpu_dab_shaders.hpp"
#include "../src/ui/brush_gpu/gpu_dab_smudge_shader.hpp"
#include "canvas_pixel_hash.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheet = 1536;   // 6 × 6 ladrilhos
constexpr int kStrokePoints = 24;
// Medido em 2026-12-21 (RX 9070 XT, 24 eventos): média de 0,002 a 0,007 nível por canal e máxima
// de 1 a 2 níveis nos seis pincéis. Os tetos deixam folga para outra placa e pegam conta errada
// (faixa trocada, patch deslocado, ponta girada ao contrário, ladrilho que não voltou).
constexpr double kMaxMeanDiff = 0.05;
constexpr int kMaxChannelDiff = 4;
// O Desfoque do processador percorre os pixels em ordem e cada um já lê os vizinhos de cima e da
// esquerda alterados no mesmo carimbo; a placa lê todos como estavam antes. A diferença é maior
// que a dos outros pincéis (medido: média 0,09, máxima 5) e tem tolerância própria.
constexpr double kMaxBlurMeanDiff = 0.2;
constexpr int kMaxBlurChannelDiff = 8;
// Borda do Desfoque com um ladrilho que nunca existiu: o processador usa o próprio pixel como
// vizinho ausente; a placa usa transparente. A diferença fica no contorno do ladrilho; o teto é
// próprio e medido neste caso (docs/GPU.md §3.11).
constexpr double kMaxBlurEdgeMeanDiff = 0.5;
constexpr int kMaxBlurEdgeChannelDiff = 8;
constexpr int kBlurEdgeSheet = 512;   // 2 × 2 ladrilhos, só um pintado
constexpr int kBlurEdgePoints = 12;
constexpr double kCoarsePatchBrushPx = 2400;   // acima de 2048 px o patch vira blocos de 2×2

// Os seis pincéis são medidos antes de o teste decidir: a saída mostra todos, não só o primeiro.
bool g_all_close = true;

// Quadro em andamento: faixas de cor opacas, um trecho semitransparente e um canto vazio.
std::shared_ptr<Canvas> MakeSheet() {
    auto canvas = std::make_shared<Canvas>(kSheet, kSheet, 300.0);
    Layer* layer = canvas->ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            if (tx == 0 && ty == 0) {
                continue;   // canto vazio: o dedo arrasta tinta para o transparente
            }
            Color32* data = layer->Grid().GetOrCreateTile(tx, ty)->Data();
            for (int y = 0; y < Tile::SIZE; ++y) {
                for (int x = 0; x < Tile::SIZE; ++x) {
                    const int gx = tx * Tile::SIZE + x;
                    const int gy = ty * Tile::SIZE + y;
                    const uint8_t alpha = (tx == 3) ? static_cast<uint8_t>(64 + (gy / 8) % 160) : 255;
                    data[y * Tile::SIZE + x] =
                        Color32(static_cast<uint8_t>(30 + (gx / 3) % 200), static_cast<uint8_t>(40 + (gy / 2) % 180),
                                static_cast<uint8_t>((gx / 96) % 2 ? 210 : 40), alpha);
                }
            }
        }
    }
    layer->BumpRevision();
    return canvas;
}

std::vector<uint8_t> Flatten(const Canvas& canvas) {
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4, 0);
    const SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int ty = 0; ty * Tile::SIZE < height; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < width; ++tx) {
            const Tile* tile = grid.GetTile(tx, ty);
            if (!tile) {
                continue;
            }
            for (int y = 0; y < Tile::SIZE && ty * Tile::SIZE + y < height; ++y) {
                const int32_t copy_x = std::min<int32_t>(Tile::SIZE, width - tx * Tile::SIZE);
                const size_t at = (static_cast<size_t>(ty * Tile::SIZE + y) * width + tx * Tile::SIZE) * 4;
                std::memcpy(pixels.data() + at, tile->Data() + y * Tile::SIZE, static_cast<size_t>(copy_x) * 4);
            }
        }
    }
    return pixels;
}

// Risco em S pela folha, com a pressão variando.
StrokePoint PointAt(int i) {
    const double t = static_cast<double>(i) / kStrokePoints;
    const double x = 200 + (kSheet - 400) * t;
    const double y = kSheet / 2 + 380 * std::sin(t * 6.2831853);
    return StrokePoint(Vec2(x, y), 0.6 + 0.4 * std::sin(t * 9.0), 0.0, 0.0, t * 400.0);
}

struct Result {
    std::vector<uint8_t> pixels;
    bool accelerated = false;
    bool resident = false;
    bool deferred = false;
};

// O que o documento tem além do pincel e que muda a conta do carimbo.
enum class Setup {
    Plain,
    LockedAlpha,     // camada com a transparência travada
    RectSelection,   // seleção retangular no meio da folha
    MaskSelection,   // seleção por máscara (um losango)
};
Setup g_setup = Setup::Plain;

void ApplySetup(Canvas& canvas) {
    const int32_t quarter = kSheet / 4;
    if (g_setup == Setup::LockedAlpha) {
        canvas.ActiveLayer()->SetLockTransparency(true);
    }
    if (g_setup == Setup::RectSelection) {
        canvas.GetSelection().SelectRect(RectI(quarter, quarter, kSheet - quarter, kSheet - quarter));
    }
    if (g_setup == Setup::MaskSelection) {
        const double mid = kSheet / 2;
        const double reach = kSheet / 2 - quarter / 2;
        canvas.GetSelection().SelectPolygon(
            {Vec2(mid, mid - reach), Vec2(mid + reach, mid), Vec2(mid, mid + reach), Vec2(mid - reach, mid)},
            kSheet, kSheet);
        assert(canvas.GetSelection().Kind() == SelectionKind::Mask);
    }
}

Result PaintOn(Canvas& canvas, const BrushParams& params, DabAccelerator* accelerator,
               GpuDabAccelerator* resident, const std::function<StrokePoint(int)>& point_at, int points) {
    if (resident) {
        resident->PrepareResident(canvas.ActiveLayer());
    }
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(Color32(220, 60, 30, 255));
    engine.SetDabAccelerator(accelerator);
    engine.BeginStroke(canvas, point_at(0));
    Result result;
    result.accelerated = engine.IsStrokeAccelerated();
    result.resident = resident != nullptr && resident->IsResident();
    result.deferred = engine.TilesDeferred();
    assert(result.deferred == result.resident);
    for (int i = 1; i <= points; ++i) {
        engine.UpdateStroke(canvas, point_at(i));
    }
    engine.EndStroke(canvas);
    result.pixels = Flatten(canvas);
    return result;
}

// `resident`: a camada fica só na placa durante o traço e os ladrilhos recebem tudo no fim.
Result Paint(const BrushParams& params, DabAccelerator* accelerator, GpuDabAccelerator* resident = nullptr) {
    const std::shared_ptr<Canvas> canvas = MakeSheet();
    ApplySetup(*canvas);
    return PaintOn(*canvas, params, accelerator, resident, PointAt, kStrokePoints);
}

// Até este alfa (de 255) a cor do pixel não é comparada.
constexpr int kBarelyVisibleAlpha = 2;

struct Diff {
    double mean = 0;
    int max = 0;
    long long touched = 0;
};

Diff Compare(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const std::vector<uint8_t>& before) {
    Diff diff;
    long long total = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
        if (std::memcmp(&a[i], &before[i], 4) == 0 && std::memcmp(&b[i], &before[i], 4) == 0) {
            continue;
        }
        ++diff.touched;
        // Pixel quase transparente dos dois lados: a cor dele não aparece (alfa 1 contra alfa 0 pode
        // ter qualquer cor de um lado e nenhuma do outro), então só o alfa é comparado.
        const bool barely_there = a[i + 3] <= kBarelyVisibleAlpha && b[i + 3] <= kBarelyVisibleAlpha;
        for (int c = barely_there ? 3 : 0; c < 4; ++c) {
            const int delta = std::abs(a[i + c] - b[i + c]);
            diff.max = std::max(diff.max, delta);
            total += delta;
        }
    }
    diff.mean = diff.touched ? static_cast<double>(total) / (4.0 * diff.touched) : 0.0;
    return diff;
}

BrushParams OilReal(double size) {
    return DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, size);
}

// Variante do Óleo Real sem ponta nem textura, com outro espaço de mistura.
BrushParams PlainSmudge(double size, ColorMixMode mode) {
    BrushParams params = OilReal(size);
    params.custom_tip.reset();
    params.texture.reset();
    params.mix_mode = mode;
    return params;
}

BrushParams OilSmudge(double size) {
    return DrawTest::HeavyStroke::PresetAt("builtin_oil_smudge", size);
}

BrushParams PlainFinger(double size) {
    return DrawTest::HeavyStroke::PresetAt("builtin_smudge", size);
}

// O Pincel de Tinta de fábrica (carrega tinta, mistura de pigmento) num dos modos que aceitam o patch.
BrushParams InkBrush(double size, BrushPaintMode mode) {
    BrushParams params = DrawTest::HeavyStroke::PresetAt("builtin_ink_brush", size);
    params.mode = mode;
    return params;
}

BrushParams BlurBrush(double size) {
    return DrawTest::HeavyStroke::PresetAt("builtin_blur", size);
}

// Um pincel de fábrica de modo de pintura, no tamanho e no espaço de mistura pedidos.
BrushParams PaintBrush(const char* preset_id, double size, ColorMixMode mix) {
    BrushParams params = DrawTest::HeavyStroke::PresetAt(preset_id, size);
    params.mix_mode = mix;
    return params;
}

bool CheckClose(const char* name, const BrushParams& params, GpuDabAccelerator& gpu,
                const std::vector<uint8_t>& before, double max_mean = kMaxMeanDiff, int max_channel = kMaxChannelDiff) {
    const Result by_cpu = Paint(params, nullptr);
    const Result by_gpu = Paint(params, &gpu);
    assert(!by_cpu.accelerated);
    if (!by_gpu.accelerated) {
        std::cout << "  " << name << ": a placa recusou o traco (sem OpenGL?): comparacao pulada\n";
        return false;
    }
    const Result again = Paint(params, &gpu);
    assert(again.pixels == by_gpu.pixels);   // a placa repetida dá o mesmo documento
    // Camada residente: os mesmos programas, só a hora de devolver os pixels muda. O documento tem
    // de ser idêntico ao do traço que devolve a cada passo.
    const Result kept = Paint(params, &gpu, &gpu);
    assert(kept.accelerated && kept.resident && kept.deferred);
    assert(!by_gpu.resident && !by_gpu.deferred);
    assert(kept.pixels == by_gpu.pixels);
    const Diff diff = Compare(by_cpu.pixels, by_gpu.pixels, before);
    std::cout << "  " << name << ": " << diff.touched << " pixels tocados, diferenca media " << diff.mean
              << ", maxima " << diff.max << "\n";
    g_all_close = g_all_close && diff.touched > 0 && diff.mean < max_mean && diff.max <= max_channel;
    return true;
}

// Folha 512×512 com só o ladrilho da direita (1,0) pintado: o da esquerda nunca existiu.
std::shared_ptr<Canvas> MakeBlurEdgeSheet() {
    auto canvas = std::make_shared<Canvas>(kBlurEdgeSheet, kBlurEdgeSheet, 300.0);
    Layer* layer = canvas->ActiveLayer();
    Color32* data = layer->Grid().GetOrCreateTile(1, 0)->Data();
    for (int y = 0; y < Tile::SIZE; ++y) {
        for (int x = 0; x < Tile::SIZE; ++x) {
            data[y * Tile::SIZE + x] =
                Color32(static_cast<uint8_t>(40 + x % 160), static_cast<uint8_t>(70 + y % 150),
                        static_cast<uint8_t>(100 + (x + y) % 120), 255);
        }
    }
    layer->BumpRevision();
    return canvas;
}

StrokePoint BlurEdgePointAt(int i) {
    const double t = static_cast<double>(i) / kBlurEdgePoints;
    return StrokePoint(Vec2(190.0 + 132.0 * t, 128.0 + 40.0 * std::sin(t * 3.0)), 1.0, 0.0, 0.0, t * 200.0);
}

Result PaintBlurEdge(const BrushParams& params, DabAccelerator* accelerator) {
    const std::shared_ptr<Canvas> canvas = MakeBlurEdgeSheet();
    return PaintOn(*canvas, params, accelerator, nullptr, BlurEdgePointAt, kBlurEdgePoints);
}

// A seleção é editada entre dois traços na mesma folha e com o mesmo acelerador: a máscara da
// placa tem de ser reenviada, não reaproveitada do primeiro traço.
void TestSelectionEditedBetweenStrokes(GpuDabAccelerator& gpu) {
    const BrushParams params = OilReal(300);
    auto cpu_canvas = MakeSheet();
    auto gpu_canvas = MakeSheet();
    const double mid = kSheet / 2;
    const double reach = kSheet * 0.2;
    for (Canvas* canvas : {cpu_canvas.get(), gpu_canvas.get()}) {
        const double cx = kSheet * 0.3;
        canvas->GetSelection().SelectPolygon(
            {Vec2(cx, mid - reach), Vec2(cx + reach, mid), Vec2(cx, mid + reach), Vec2(cx - reach, mid)},
            kSheet, kSheet);
    }
    const Result first_cpu = PaintOn(*cpu_canvas, params, nullptr, nullptr, PointAt, kStrokePoints);
    const Result first_gpu = PaintOn(*gpu_canvas, params, &gpu, nullptr, PointAt, kStrokePoints);
    assert(!first_cpu.accelerated && first_gpu.accelerated);
    const double shift = kSheet * 0.35;
    cpu_canvas->GetSelection().Translate(static_cast<int32_t>(shift), 0);
    gpu_canvas->GetSelection().Translate(static_cast<int32_t>(shift), 0);
    const Result second_cpu = PaintOn(*cpu_canvas, params, nullptr, nullptr, PointAt, kStrokePoints);
    const Result second_gpu = PaintOn(*gpu_canvas, params, &gpu, nullptr, PointAt, kStrokePoints);
    assert(second_gpu.accelerated);
    const Diff diff = Compare(second_cpu.pixels, second_gpu.pixels, Flatten(*MakeSheet()));
    std::cout << "  selecao editada entre dois tracos: " << diff.touched << " pixels tocados, diferenca media "
              << diff.mean << ", maxima " << diff.max << "\n";
    g_all_close = g_all_close && diff.touched > 0 && diff.mean < kMaxMeanDiff && diff.max <= kMaxChannelDiff;
    std::cout << "Teste 8: selecao editada entre dois tracos reenvia a mascara. OK\n";
}

// O GLSL sai das constantes do motor: nenhum token sobrou sem substituição e o dither é o mesmo
// hash de brush_tile_stamper_math.hpp.
void TestShaderSources() {
    for (const std::string& source :
         {GpuDab::MixSpaceGlsl(), GpuDab::DepositCommonGlsl(), GpuDab::AbsorbMixFragment(),
          GpuDab::AbsorbPlainFragment(), GpuDab::SmudgeMixDepositFragment(), GpuDab::SmudgePlainDepositFragment(),
          GpuDab::BlurFragment(), GpuDab::PaintFragment(false), GpuDab::PaintFragment(true)}) {
        assert(source.find('$') == std::string::npos);
    }
    const std::string deposit = GpuDab::DepositCommonGlsl();
    assert(deposit.find(std::format("{:#x}u", kDitherXStride)) != std::string::npos);
    assert(deposit.find(std::format("{}", kQuantizeExactEpsilon)) != std::string::npos);
    assert(GpuDab::MixSpaceGlsl().find(std::format("{}", kSrgbKnee)) != std::string::npos);
    // Uma família, um programa: chaves de outro modo não aparecem no texto.
    assert(GpuDab::BlurFragment().find("blur_mode") == std::string::npos);
    assert(GpuDab::PaintFragment(false).find("paint_mode") == std::string::npos);
    assert(GpuDab::SmudgePlainDepositFragment().find("plain_ink") == std::string::npos);
    std::cout << "Teste 0: shaders gerados das constantes do motor, um programa por familia. OK\n";
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestShaderSources();
    GpuDabAccelerator gpu;
    const std::vector<uint8_t> before = Flatten(*MakeSheet());

    // Pincel que o acelerador não aceita (a Renda, que é fita): o motor nem tenta, e o documento é o de sempre.
    BrushParams pen = DrawTest::HeavyStroke::PresetAt("builtin_lace_ribbon", 60);
    const Result pen_plain = Paint(pen, nullptr);
    const Result pen_offered = Paint(pen, &gpu);
    assert(!pen_offered.accelerated);
    assert(pen_offered.pixels == pen_plain.pixels);
    std::cout << "Teste 1: pincel fora do acelerador sai igual ao de sempre. OK\n";

    bool ran = CheckClose("Oleo Real 120 px (ponta e textura)", OilReal(120), gpu, before);
    if (ran) {
        CheckClose("Oleo Real 420 px (ponta e textura)", OilReal(420), gpu, before);
        CheckClose("pigmento 300 px, ponta redonda", PlainSmudge(300, ColorMixMode::Pigment), gpu, before);
        CheckClose("perceptual 300 px, ponta redonda", PlainSmudge(300, ColorMixMode::Perceptual), gpu, before);
        CheckClose("regular com tinta 300 px", PlainSmudge(300, ColorMixMode::Regular), gpu, before);
        CheckClose("Oleo Real 2400 px (patch em blocos, maior que a folha)", OilReal(kCoarsePatchBrushPx), gpu, before);
        assert(g_all_close);
        std::cout << "Teste 2: carimbo pela placa perto do processador em 6 pinceis. OK\n";

        CheckClose("Borrao de Oleo 120 px (mistura na ponta)", OilSmudge(120), gpu, before);
        CheckClose("Borrao de Oleo 420 px (mistura na ponta)", OilSmudge(420), gpu, before);
        CheckClose("Borrao de Oleo 2400 px (patch em blocos)", OilSmudge(kCoarsePatchBrushPx), gpu, before);
        assert(g_all_close);
        std::cout << "Teste 3: mistura dentro da ponta pela placa perto do processador. OK\n";

        CheckClose("Borrao (dedo simples) 120 px", PlainFinger(120), gpu, before);
        CheckClose("Borrao (dedo simples) 420 px", PlainFinger(420), gpu, before);
        CheckClose("Borrao (dedo simples) 2400 px (patch em blocos)", PlainFinger(kCoarsePatchBrushPx), gpu, before);
        g_setup = Setup::LockedAlpha;
        CheckClose("transparencia travada, Borrao 300 px", PlainFinger(300), gpu, before);
        g_setup = Setup::MaskSelection;
        CheckClose("selecao por mascara, Borrao 300 px", PlainFinger(300), gpu, before);
        g_setup = Setup::Plain;
        assert(g_all_close);
        std::cout << "Teste 5: dedo sem mistura pela placa perto do processador. OK\n";

        CheckClose("Pincel de Tinta 120 px", InkBrush(120, BrushPaintMode::Color), gpu, before);
        CheckClose("Pincel de Tinta 420 px", InkBrush(420, BrushPaintMode::Color), gpu, before);
        CheckClose("Pincel de Tinta 420 px, modo Pincel", InkBrush(420, BrushPaintMode::Brush), gpu, before);
        CheckClose("Pincel de Tinta 420 px, modo Aquarela", InkBrush(420, BrushPaintMode::WaterColor), gpu, before);
        g_setup = Setup::LockedAlpha;
        CheckClose("transparencia travada, Pincel de Tinta 300 px", InkBrush(300, BrushPaintMode::Color), gpu, before);
        g_setup = Setup::Plain;
        assert(g_all_close);
        std::cout << "Teste 6: pincel que carrega tinta pela placa perto do processador. OK\n";

        CheckClose("Desfoque 120 px", BlurBrush(120), gpu, before, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
        CheckClose("Desfoque 420 px", BlurBrush(420), gpu, before, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
        CheckClose("Desfoque 2400 px", BlurBrush(kCoarsePatchBrushPx), gpu, before, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
        g_setup = Setup::LockedAlpha;
        CheckClose("transparencia travada, Desfoque 300 px", BlurBrush(300), gpu, before, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
        g_setup = Setup::MaskSelection;
        CheckClose("selecao por mascara, Desfoque 300 px", BlurBrush(300), gpu, before, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
        g_setup = Setup::Plain;
        assert(g_all_close);
        std::cout << "Teste 7: Desfoque pela placa perto do processador (tolerancia propria). OK\n";

        // Com a mistura Regular o acelerador recusa (o processador é mais rápido) e o documento é o de sempre.
        const BrushParams plain_pen = PaintBrush("builtin_pen", 300, ColorMixMode::Regular);
        const Result pen_by_gpu = Paint(plain_pen, &gpu);
        assert(!pen_by_gpu.accelerated && pen_by_gpu.pixels == Paint(plain_pen, nullptr).pixels);
        for (const ColorMixMode mix : {ColorMixMode::Pigment, ColorMixMode::Perceptual}) {
            const std::string space = mix == ColorMixMode::Regular ? "regular" : mix == ColorMixMode::Pigment ? "pigmento" : "perceptual";
            for (const char* preset : {"builtin_pen", "builtin_oil", "builtin_water", "builtin_marker"}) {
                CheckClose((std::string(preset) + " 300 px, " + space).c_str(), PaintBrush(preset, 300, mix), gpu, before);
            }
        }
        CheckClose("aquarela 2400 px, pigmento", PaintBrush("builtin_water", kCoarsePatchBrushPx, ColorMixMode::Pigment), gpu, before);
        g_setup = Setup::LockedAlpha;
        CheckClose("transparencia travada, aquarela 300 px pigmento", PaintBrush("builtin_water", 300, ColorMixMode::Pigment), gpu, before);
        CheckClose("transparencia travada, marcador 300 px pigmento", PaintBrush("builtin_marker", 300, ColorMixMode::Pigment), gpu, before);
        g_setup = Setup::MaskSelection;
        CheckClose("selecao por mascara, pincel oleo 300 px", PaintBrush("builtin_oil", 300, ColorMixMode::Perceptual), gpu, before);
        g_setup = Setup::Plain;
        assert(g_all_close);
        std::cout << "Teste 11: modos de pintura pela placa perto do processador. OK\n";

        g_setup = Setup::LockedAlpha;
        CheckClose("transparencia travada, Oleo Real 420 px", OilReal(420), gpu, before);
        g_setup = Setup::RectSelection;
        CheckClose("selecao retangular, Oleo Real 420 px", OilReal(420), gpu, before);
        g_setup = Setup::MaskSelection;
        CheckClose("selecao por mascara, Oleo Real 420 px", OilReal(420), gpu, before);
        CheckClose("selecao por mascara, Borrao de Oleo 300 px", OilSmudge(300), gpu, before);
        g_setup = Setup::Plain;
        assert(g_all_close);
        std::cout << "Teste 4: trava de transparencia e selecao pela placa perto do processador. OK\n";

        TestSelectionEditedBetweenStrokes(gpu);
        const std::vector<uint8_t> edge_before = Flatten(*MakeBlurEdgeSheet());
        const Result edge_cpu = PaintBlurEdge(BlurBrush(120), nullptr);
        const Result edge_gpu = PaintBlurEdge(BlurBrush(120), &gpu);
        assert(!edge_cpu.accelerated && edge_gpu.accelerated);
        const Diff edge_diff = Compare(edge_cpu.pixels, edge_gpu.pixels, edge_before);
        std::cout << "  Desfoque na borda de ladrilho nunca pintado: " << edge_diff.touched
                  << " pixels tocados, diferenca media " << edge_diff.mean << ", maxima " << edge_diff.max << "\n";
        assert(edge_diff.touched > 0 && edge_diff.mean < kMaxBlurEdgeMeanDiff &&
               edge_diff.max <= kMaxBlurEdgeChannelDiff);
        std::cout << "Teste 9: Desfoque na borda de area nunca pintada dentro da tolerancia propria. OK\n";
        assert(g_all_close);

        // Entre traços o carimbo guarda a camada na placa; devolvida, não segura mais nada, e o
        // traço seguinte sai igual (as texturas são refeitas).
        const Result before_release = Paint(OilReal(420), &gpu);
        assert(before_release.accelerated);
        const uint64_t layer_bytes = uint64_t{kSheet} * kSheet * 4;
        assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) >= layer_bytes);
        gpu.ReleaseIdleMemory();
        assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) < layer_bytes);   // a camada saiu
        const Result after_release = Paint(OilReal(420), &gpu);
        assert(after_release.accelerated && after_release.pixels == before_release.pixels);
        // Quem precisa do espaço pede pela placa, sem conhecer o carimbo.
        assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) >= layer_bytes);
        Gpu::Context::ReclaimIdle();
        assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) < layer_bytes);
        std::cout << "Teste 12: o carimbo devolve a memoria guardada entre tracos, sozinho ou a pedido. OK\n";

        // Teto único: a memória simulada da vista ocupa tudo; o carimbo tem de recusar o traço.
        Gpu::Settings::SetTextureBytes(Gpu::Front::View, uint64_t{1} << 50);
        const Result refused = Paint(OilReal(120), &gpu);
        const QString reason = Gpu::Settings::CurrentStatus().stamp_reason;
        Gpu::Settings::SetTextureBytes(Gpu::Front::View, 0);
        assert(!refused.accelerated);
        assert(reason.contains(QStringLiteral("teto único")));
        std::cout << "Teste 10: o teto de memoria de video e unico para vista e carimbo. OK\n";
    }
    std::cout << "GpuDab: OK\n";
    return 0;
}
