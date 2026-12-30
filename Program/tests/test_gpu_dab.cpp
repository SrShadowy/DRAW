// F64d (BETA): o carimbo do dedo com mistura pela placa de vídeo contra o do processador.
// O resultado não é igual bit a bit (ponto flutuante de 32 bits, funções exatas no lugar das
// tabelas), então a comparação é por tolerância: diferença média e máxima por canal. O que é exato:
// a placa repetida dá sempre o mesmo documento, e um pincel que o acelerador não aceita sai igual
// ao de sempre. Sem OpenGL na plataforma o teste confere só essa última parte.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_ink_dynamics.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/gpu/gpu_context.hpp"
#include "../src/ui/gpu/gpu_dab_accelerator.hpp"
#include "../src/ui/gpu/gpu_dab_blur_shader.hpp"
#include "../src/ui/gpu/gpu_dab_paint_shader.hpp"
#include "../src/ui/gpu/gpu_dab_shaders.hpp"
#include "../src/ui/gpu/gpu_dab_smudge_shader.hpp"
#include "../src/ui/gpu/gpu_layer_session.hpp"
#include "../src/ui/gpu/gpu_work_queue.hpp"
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
#include <unordered_map>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheet = 1536;   // 6 × 6 ladrilhos
constexpr int kLongSheet = 4608;   // 18 × 18 ladrilhos: três blocos da volta dos pixels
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
// próprio e medido neste caso (docs/GPU.md §4.2).
constexpr double kMaxBlurEdgeMeanDiff = 0.5;
constexpr int kMaxBlurEdgeChannelDiff = 8;
constexpr int kBlurEdgeSheet = 512;   // 2 × 2 ladrilhos, só um pintado
constexpr int kBlurEdgePoints = 12;
constexpr double kCoarsePatchBrushPx = 2400;   // acima de 2048 px o patch vira blocos de 2×2
// Até este alfa (de 255) a cor do pixel não é comparada.
constexpr int kBarelyVisibleAlpha = 2;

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

// O que o documento tem além do pincel e que muda a conta do carimbo. Passado explicitamente por
// teste: antes era um global e um teste deixava o cenário para o seguinte.
enum class Setup {
    Plain,
    LockedAlpha,     // camada com a transparência travada
    RectSelection,   // seleção retangular no meio da folha
    MaskSelection,   // seleção por máscara (um losango)
    StrokeArea,      // F65: uma linha de referência em pé, e o traço preso ao lado em que começou
};

constexpr int kWallX = 900;   // no meio do risco, longe da borda dos ladrilhos
constexpr int kWallWidth = 5;

void AddReferenceWall(Canvas& canvas) {
    const LayerPtr lines = canvas.AddLayer("Linhas");
    for (int y = 0; y < canvas.Height(); ++y) {
        for (int x = kWallX; x < kWallX + kWallWidth; ++x) {
            lines->Grid().SetPixel(x, y, Color32(0, 0, 0, 255));
        }
    }
    lines->SetReference(true);
    canvas.SetActiveLayerIndex(0);
}

void ApplySetup(Canvas& canvas, Setup setup) {
    if (setup == Setup::StrokeArea) {
        AddReferenceWall(canvas);
    }
    const int32_t quarter = kSheet / 4;
    if (setup == Setup::LockedAlpha) {
        canvas.ActiveLayer()->SetLockTransparency(true);
    }
    if (setup == Setup::RectSelection) {
        canvas.GetSelection().SelectRect(RectI(quarter, quarter, kSheet - quarter, kSheet - quarter));
    }
    if (setup == Setup::MaskSelection) {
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
Result Paint(const BrushParams& params, DabAccelerator* accelerator, GpuDabAccelerator* resident = nullptr,
             Setup setup = Setup::Plain) {
    const std::shared_ptr<Canvas> canvas = MakeSheet();
    ApplySetup(*canvas, setup);
    BrushParams brush = params;
    brush.stay_in_area = setup == Setup::StrokeArea;
    return PaintOn(*canvas, brush, accelerator, resident, PointAt, kStrokePoints);
}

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

// Estado de um cenário do GpuDab: um acelerador, a folha de referência e o resultado acumulado dos
// seis pincéis. Fica no main como um objeto local; cada teste recebe o mesmo estado de propósito
// (o acelerador guarda camada e programas entre traços), mas nenhum cenário vaza para o outro.
struct Harness {
    GpuDabAccelerator gpu;
    std::vector<uint8_t> before = Flatten(*MakeSheet());
    bool all_close = true;

    bool CheckClose(const char* name, const BrushParams& params, Setup setup = Setup::Plain,
                    double max_mean = kMaxMeanDiff, int max_channel = kMaxChannelDiff) {
        const Result by_cpu = Paint(params, nullptr, nullptr, setup);
        const Result by_gpu = Paint(params, &gpu, nullptr, setup);
        assert(!by_cpu.accelerated);
        if (!by_gpu.accelerated) {
            std::cout << "  " << name << ": a placa recusou o traco (sem OpenGL?): comparacao pulada\n";
            return false;
        }
        const Result again = Paint(params, &gpu, nullptr, setup);
        assert(again.pixels == by_gpu.pixels);   // a placa repetida dá o mesmo documento
        // Camada residente: os mesmos programas, só a hora de devolver os pixels muda. O documento
        // tem de ser idêntico ao do traço que devolve a cada passo.
        const Result kept = Paint(params, &gpu, &gpu, setup);
        assert(kept.accelerated && kept.resident && kept.deferred);
        assert(!by_gpu.resident && !by_gpu.deferred);
        assert(kept.pixels == by_gpu.pixels);
        const Diff diff = Compare(by_cpu.pixels, by_gpu.pixels, before);
        std::cout << "  " << name << ": " << diff.touched << " pixels tocados, diferenca media " << diff.mean
                  << ", maxima " << diff.max << "\n";
        all_close = all_close && diff.touched > 0 && diff.mean < max_mean && diff.max <= max_channel;
        return true;
    }
};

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
    std::cout << "Teste shaders: gerados das constantes do motor, um programa por familia. OK\n";
}

void TestUnsupportedBrush(Harness& h) {
    // Pincel que o acelerador não aceita (a Renda, que é fita): o motor nem tenta, e o documento é o de sempre.
    BrushParams pen = DrawTest::HeavyStroke::PresetAt("builtin_lace_ribbon", 60);
    const Result pen_plain = Paint(pen, nullptr);
    const Result pen_offered = Paint(pen, &h.gpu);
    assert(!pen_offered.accelerated);
    assert(pen_offered.pixels == pen_plain.pixels);
    std::cout << "Teste pincel fora do acelerador: sai igual ao de sempre. OK\n";
}

// Primeiro cenário com a placa; devolve false se a placa não existe (sem OpenGL).
bool TestSmudgeDeposit(Harness& h) {
    const bool ran = h.CheckClose("Oleo Real 120 px (ponta e textura)", OilReal(120));
    if (!ran) {
        return false;
    }
    h.CheckClose("Oleo Real 420 px (ponta e textura)", OilReal(420));
    h.CheckClose("pigmento 300 px, ponta redonda", PlainSmudge(300, ColorMixMode::Pigment));
    h.CheckClose("perceptual 300 px, ponta redonda", PlainSmudge(300, ColorMixMode::Perceptual));
    h.CheckClose("regular com tinta 300 px", PlainSmudge(300, ColorMixMode::Regular));
    h.CheckClose("Oleo Real 2400 px (patch em blocos, maior que a folha)", OilReal(kCoarsePatchBrushPx));
    assert(h.all_close);
    std::cout << "Teste carimbo pela placa: perto do processador em 6 pinceis. OK\n";
    return true;
}

void TestTipMix(Harness& h) {
    h.CheckClose("Borrao de Oleo 120 px (mistura na ponta)", OilSmudge(120));
    h.CheckClose("Borrao de Oleo 420 px (mistura na ponta)", OilSmudge(420));
    h.CheckClose("Borrao de Oleo 2400 px (patch em blocos)", OilSmudge(kCoarsePatchBrushPx));
    assert(h.all_close);
    std::cout << "Teste mistura dentro da ponta: perto do processador. OK\n";
}

void TestPlainFinger(Harness& h) {
    h.CheckClose("Borrao (dedo simples) 120 px", PlainFinger(120));
    h.CheckClose("Borrao (dedo simples) 420 px", PlainFinger(420));
    h.CheckClose("Borrao (dedo simples) 2400 px (patch em blocos)", PlainFinger(kCoarsePatchBrushPx));
    h.CheckClose("transparencia travada, Borrao 300 px", PlainFinger(300), Setup::LockedAlpha);
    h.CheckClose("selecao por mascara, Borrao 300 px", PlainFinger(300), Setup::MaskSelection);
    assert(h.all_close);
    std::cout << "Teste dedo sem mistura: perto do processador. OK\n";
}

void TestCarryInk(Harness& h) {
    h.CheckClose("Pincel de Tinta 120 px", InkBrush(120, BrushPaintMode::Color));
    h.CheckClose("Pincel de Tinta 420 px", InkBrush(420, BrushPaintMode::Color));
    h.CheckClose("Pincel de Tinta 420 px, modo Pincel", InkBrush(420, BrushPaintMode::Brush));
    h.CheckClose("Pincel de Tinta 420 px, modo Aquarela", InkBrush(420, BrushPaintMode::WaterColor));
    h.CheckClose("transparencia travada, Pincel de Tinta 300 px", InkBrush(300, BrushPaintMode::Color), Setup::LockedAlpha);
    assert(h.all_close);
    std::cout << "Teste pincel que carrega tinta: perto do processador. OK\n";
}

void TestBlur(Harness& h) {
    h.CheckClose("Desfoque 120 px", BlurBrush(120), Setup::Plain, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
    h.CheckClose("Desfoque 420 px", BlurBrush(420), Setup::Plain, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
    h.CheckClose("Desfoque 2400 px", BlurBrush(kCoarsePatchBrushPx), Setup::Plain, kMaxBlurMeanDiff, kMaxBlurChannelDiff);
    h.CheckClose("transparencia travada, Desfoque 300 px", BlurBrush(300), Setup::LockedAlpha, kMaxBlurMeanDiff,
                 kMaxBlurChannelDiff);
    h.CheckClose("selecao por mascara, Desfoque 300 px", BlurBrush(300), Setup::MaskSelection, kMaxBlurMeanDiff,
                 kMaxBlurChannelDiff);
    assert(h.all_close);
    std::cout << "Teste Desfoque: perto do processador (tolerancia propria). OK\n";
}

void TestPaintModes(Harness& h) {
    // Com a mistura Regular o acelerador recusa (o processador é mais rápido) e o documento é o de sempre.
    const BrushParams plain_pen = PaintBrush("builtin_pen", 300, ColorMixMode::Regular);
    const Result pen_by_gpu = Paint(plain_pen, &h.gpu);
    assert(!pen_by_gpu.accelerated && pen_by_gpu.pixels == Paint(plain_pen, nullptr).pixels);
    for (const ColorMixMode mix : {ColorMixMode::Pigment, ColorMixMode::Perceptual}) {
        const char* space = mix == ColorMixMode::Pigment ? "pigmento" : "perceptual";
        for (const char* preset : {"builtin_pen", "builtin_oil", "builtin_water", "builtin_marker"}) {
            h.CheckClose((std::string(preset) + " 300 px, " + space).c_str(), PaintBrush(preset, 300, mix));
        }
    }
    h.CheckClose("aquarela 2400 px, pigmento", PaintBrush("builtin_water", kCoarsePatchBrushPx, ColorMixMode::Pigment));
    h.CheckClose("transparencia travada, aquarela 300 px pigmento",
                 PaintBrush("builtin_water", 300, ColorMixMode::Pigment), Setup::LockedAlpha);
    h.CheckClose("transparencia travada, marcador 300 px pigmento",
                 PaintBrush("builtin_marker", 300, ColorMixMode::Pigment), Setup::LockedAlpha);
    h.CheckClose("selecao por mascara, pincel oleo 300 px",
                 PaintBrush("builtin_oil", 300, ColorMixMode::Perceptual), Setup::MaskSelection);
    assert(h.all_close);
    std::cout << "Teste modos de pintura: perto do processador. OK\n";
}

void TestLockedAlphaAndSelection(Harness& h) {
    h.CheckClose("transparencia travada, Oleo Real 420 px", OilReal(420), Setup::LockedAlpha);
    h.CheckClose("selecao retangular, Oleo Real 420 px", OilReal(420), Setup::RectSelection);
    h.CheckClose("selecao por mascara, Oleo Real 420 px", OilReal(420), Setup::MaskSelection);
    h.CheckClose("selecao por mascara, Borrao de Oleo 300 px", OilSmudge(300), Setup::MaskSelection);
    assert(h.all_close);
    std::cout << "Teste trava de transparencia e selecao: perto do processador. OK\n";
}

// Nada muda do outro lado da linha (a área entra um pouco embaixo dela, nunca passa).
bool SparesOtherSide(const std::vector<uint8_t>& pixels, const std::vector<uint8_t>& before, bool started_left) {
    for (int y = 0; y < kSheet; ++y) {
        const int from = started_left ? kWallX + kWallWidth : 0;
        const int to = started_left ? kSheet : kWallX;
        const size_t row = static_cast<size_t>(y) * kSheet;
        if (std::memcmp(&pixels[(row + from) * 4], &before[(row + from) * 4], static_cast<size_t>(to - from) * 4) != 0) {
            return false;
        }
    }
    return true;
}

void TestStrokeArea(Harness& h) {
    h.CheckClose("preso a area, Oleo Real 420 px", OilReal(420), Setup::StrokeArea);
    h.CheckClose("preso a area, pincel oleo 300 px", PaintBrush("builtin_oil", 300, ColorMixMode::Perceptual),
                 Setup::StrokeArea);
    h.CheckClose("preso a area, Borrao 300 px", PlainFinger(300), Setup::StrokeArea);
    h.CheckClose("preso a area, Desfoque 300 px", BlurBrush(300), Setup::StrokeArea, kMaxBlurMeanDiff,
                 kMaxBlurChannelDiff);
    assert(h.all_close);
    // Dois traços seguidos, um de cada lado: a máscara do primeiro não pode sobrar para o segundo.
    auto canvas = MakeSheet();
    AddReferenceWall(*canvas);
    BrushParams params = OilReal(420);
    params.stay_in_area = true;
    const Result left = PaintOn(*canvas, params, &h.gpu, nullptr, PointAt, kStrokePoints);
    assert(left.accelerated && left.pixels != h.before && SparesOtherSide(left.pixels, h.before, true));
    const auto backwards = [](int i) {
        StrokePoint point = PointAt(kStrokePoints - i);
        point.timestamp = PointAt(i).timestamp;
        return point;
    };
    const Result right = PaintOn(*canvas, params, &h.gpu, nullptr, backwards, kStrokePoints);
    assert(right.accelerated && right.pixels != left.pixels && SparesOtherSide(right.pixels, left.pixels, false));
    std::cout << "Teste preso a area: perto do processador, e cada traco com a area dele. OK\n";
}

// A seleção é editada entre dois traços na mesma folha e com o mesmo acelerador: a máscara da
// placa tem de ser reenviada, não reaproveitada do primeiro traço.
void TestSelectionEdited(Harness& h) {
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
    const Result first_gpu = PaintOn(*gpu_canvas, params, &h.gpu, nullptr, PointAt, kStrokePoints);
    assert(!first_cpu.accelerated && first_gpu.accelerated);
    const double shift = kSheet * 0.35;
    cpu_canvas->GetSelection().Translate(static_cast<int32_t>(shift), 0);
    gpu_canvas->GetSelection().Translate(static_cast<int32_t>(shift), 0);
    const Result second_cpu = PaintOn(*cpu_canvas, params, nullptr, nullptr, PointAt, kStrokePoints);
    const Result second_gpu = PaintOn(*gpu_canvas, params, &h.gpu, nullptr, PointAt, kStrokePoints);
    assert(second_gpu.accelerated);
    const Diff diff = Compare(second_cpu.pixels, second_gpu.pixels, Flatten(*MakeSheet()));
    std::cout << "  selecao editada entre dois tracos: " << diff.touched << " pixels tocados, diferenca media "
              << diff.mean << ", maxima " << diff.max << "\n";
    h.all_close = h.all_close && diff.touched > 0 && diff.mean < kMaxMeanDiff && diff.max <= kMaxChannelDiff;
    assert(h.all_close);
    std::cout << "Teste selecao editada: reenvia a mascara entre dois tracos. OK\n";
}

void TestBlurEdge(Harness& h) {
    const std::vector<uint8_t> edge_before = Flatten(*MakeBlurEdgeSheet());
    const Result edge_cpu = PaintBlurEdge(BlurBrush(120), nullptr);
    const Result edge_gpu = PaintBlurEdge(BlurBrush(120), &h.gpu);
    assert(!edge_cpu.accelerated && edge_gpu.accelerated);
    const Diff edge_diff = Compare(edge_cpu.pixels, edge_gpu.pixels, edge_before);
    std::cout << "  Desfoque na borda de ladrilho nunca pintado: " << edge_diff.touched
              << " pixels tocados, diferenca media " << edge_diff.mean << ", maxima " << edge_diff.max << "\n";
    assert(edge_diff.touched > 0 && edge_diff.mean < kMaxBlurEdgeMeanDiff &&
           edge_diff.max <= kMaxBlurEdgeChannelDiff);
    assert(h.all_close);
    std::cout << "Teste Desfoque na borda de area nunca pintada: dentro da tolerancia propria. OK\n";
}

// Folha nova: durante o traço residente a tinta só está na placa e os ladrilhos da memória seguem
// vazios. O motor não pode tomá-los por vazios (o carimbo seguinte sumiria) nem varrê-los de novo.
void TestEmptySheet(Harness& h) {
    const auto paint = [&](const BrushParams& params, bool dot, DabAccelerator* accelerator, GpuDabAccelerator* resident) {
        Canvas canvas(kSheet, kSheet, 300.0);
        if (dot) {   // um ladrilho pintado no começo do traço: o Desfoque o espalha para os vazios
            const StrokePoint start = PointAt(0);
            Tile* tile = canvas.ActiveLayer()->Grid().GetOrCreateTile(static_cast<int32_t>(start.pos.x) / Tile::SIZE,
                                                                      static_cast<int32_t>(start.pos.y) / Tile::SIZE);
            std::fill_n(tile->Data(), Tile::PIXEL_COUNT, Color32(200, 40, 90, 255));
        }
        return PaintOn(canvas, params, accelerator, resident, PointAt, kStrokePoints);
    };
    const std::vector<uint8_t> blank(h.before.size(), 0);
    for (const double size : {120.0, 900.0}) {   // carimbo pequeno e o que reparte a memória entre threads
        const Result by_cpu = paint(OilReal(size), false, nullptr, nullptr);
        const Result by_step = paint(OilReal(size), false, &h.gpu, nullptr);
        const Result kept = paint(OilReal(size), false, &h.gpu, &h.gpu);
        assert(kept.resident && kept.pixels == by_step.pixels);
        const Diff diff = Compare(by_cpu.pixels, kept.pixels, blank);
        std::cout << "  Oleo Real de " << size << " px em folha vazia: " << diff.touched << " pixels, media " << diff.mean
                  << ", maxima " << diff.max << "\n";
        assert(diff.touched > 0 && diff.mean < kMaxMeanDiff && diff.max <= kMaxChannelDiff);
    }
    const Result blur_step = paint(BlurBrush(300), true, &h.gpu, nullptr);
    const Result blur_kept = paint(BlurBrush(300), true, &h.gpu, &h.gpu);
    assert(blur_kept.resident && blur_kept.pixels == blur_step.pixels);

    // A regra, sem a placa: ladrilho já tocado e com a memória vazia só é "vazio" se a memória estiver em dia.
    SparseGrid grid;
    (void)grid.GetOrCreateTile(0, 0);
    std::unordered_map<uint64_t, TilePtr> touched{{SparseGrid::MakeKey(0, 0), nullptr}};
    for (const bool behind : {false, true}) {
        std::vector<TileWorkItem> work;
        CollectDabTileWorkItems(BlurBrush(40), grid, Vec2(100, 100), 400, 0, RectI(80, 80, 120, 120), touched, work,
                                false, behind);
        assert(work.size() == (behind ? 1u : 0u) && (work.empty() || !work[0].was_empty));
    }
    std::cout << "Teste folha vazia: residente igual ao que devolve a cada passo. OK\n";
}

// O que ficou na placa do traço anterior não é reenviado, e o que mudou por fora (processador, desfazer,
// outra camada) é. A referência devolve tudo antes de cada traço: envia sempre.
void TestTilesHeldBetweenStrokes(Harness& h) {
    const auto run = [&](bool forget, std::vector<uint64_t>& uploads) {
        const std::shared_ptr<Canvas> canvas = MakeSheet();
        HistoryManager history;
        h.gpu.ReleaseIdleMemory();
        const auto stroke = [&] {
            if (forget) {
                h.gpu.ReleaseIdleMemory();
            }
            const uint64_t before = Gpu::Settings::CurrentStatus().stamp_tiles_uploaded;
            h.gpu.PrepareResident(canvas->ActiveLayer());
            BrushEngine engine;
            engine.SetStabilizerLevel(0);
            engine.SetParams(OilReal(420));
            engine.SetActiveColor(Color32(220, 60, 30, 255));
            engine.SetDabAccelerator(&h.gpu);
            engine.BeginStroke(*canvas, PointAt(0));
            assert(h.gpu.IsResident());
            for (int i = 1; i <= kStrokePoints; ++i) {
                engine.UpdateStroke(*canvas, PointAt(i));
            }
            engine.EndStroke(*canvas);
            DocumentTransaction tx(*canvas, history, "Traço");
            tx.AdoptOldTiles(canvas->ActiveLayer()->Id(), engine.StrokeOldTiles());
            tx.Commit();
            uploads.push_back(Gpu::Settings::CurrentStatus().stamp_tiles_uploaded - before);
        };
        stroke();
        stroke();   // nada mudou por fora
        const Vec2 at = PointAt(0).pos;
        canvas->ActiveLayer()->Grid().SetPixel(static_cast<int>(at.x), static_cast<int>(at.y), Color32(0, 0, 255, 255));
        stroke();   // um ladrilho mudou pelo processador
        assert(history.Undo(*canvas) && history.Undo(*canvas));
        stroke();   // os ladrilhos voltaram pelo desfazer
        canvas->AddLayer("Outra");
        canvas->SetActiveLayerIndex(canvas->LayerCount() - 1);
        stroke();   // outra camada na mesma textura
        return Flatten(*canvas);
    };
    std::vector<uint64_t> kept;
    std::vector<uint64_t> fresh;
    assert(run(false, kept) == run(true, fresh));
    assert(fresh[1] > 0 && kept[0] == fresh[0] && kept[1] == 0 && kept[2] == 1);
    assert(kept[3] > 1 && kept[4] == fresh[4]);
    std::cout << "Teste ladrilhos guardados entre tracos: reenvia " << kept[1] << " de " << fresh[1]
              << ", e o que mudou por fora vai de novo. OK\n";
}

void TestIdleMemory(Harness& h) {
    // Entre traços o carimbo guarda a camada na placa; devolvida, não segura mais nada, e o
    // traço seguinte sai igual (as texturas são refeitas).
    const Result before_release = Paint(OilReal(420), &h.gpu);
    assert(before_release.accelerated);
    const uint64_t layer_bytes = uint64_t{kSheet} * kSheet * 4;
    assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) >= layer_bytes);
    h.gpu.ReleaseIdleMemory();
    assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) < layer_bytes);   // a camada saiu
    const Result after_release = Paint(OilReal(420), &h.gpu);
    assert(after_release.accelerated && after_release.pixels == before_release.pixels);
    // Quem precisa do espaço pede pela placa, sem conhecer o carimbo.
    assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) >= layer_bytes);
    Gpu::Context::ReclaimIdle();
    assert(Gpu::Settings::TextureBytes(Gpu::Front::Stamp) < layer_bytes);
    std::cout << "Teste memoria ociosa: o carimbo devolve o que guardava, sozinho ou a pedido. OK\n";
}

// Preparar os programas antes do primeiro traço não muda o que ele pinta, e não segura a camada.
void TestWarmUp() {
    GpuDabAccelerator cold;
    GpuDabAccelerator warm;
    warm.WarmUp();
    warm.WarmUp();   // repetir não refaz nada
    const Result expected = Paint(OilReal(120), &cold);
    const Result prepared = Paint(OilReal(120), &warm);
    assert(expected.accelerated && prepared.accelerated && prepared.pixels == expected.pixels);
    std::cout << "Teste programas prontos antes do traco: mesmo resultado. OK\n";
}

// Traço que cruza mais ladrilhos do que os dois blocos da volta aguentam: nenhum trecho se perde.
void TestLongReadback(Harness& h) {
    const auto canvas = std::make_shared<Canvas>(kLongSheet, kLongSheet, 72.0);
    SparseGrid& grid = canvas->ActiveLayer()->Grid();
    std::vector<Gpu::TileRegion> regions;
    Gpu::LayerSession session;
    assert(session.Begin(*canvas, grid, 0, 0).isEmpty());
    session.UploadTiles(Gpu::Box{0, 0, kLongSheet, kLongSheet});
    session.BindLayerTarget();
    QOpenGLExtraFunctions* gl = session.Gl();
    gl->glEnable(GL_SCISSOR_TEST);
    for (int32_t ty = 0; ty * Tile::SIZE < kLongSheet; ++ty) {
        for (int32_t tx = 0; tx * Tile::SIZE < kLongSheet; ++tx) {
            // Cada ladrilho com a sua cor e um trecho de tamanho diferente, longe da borda.
            const Gpu::TileRegion region{grid.GetOrCreateTile(tx, ty), tx, ty, tx * Tile::SIZE + 1 + tx,
                                         ty * Tile::SIZE + 1, (tx + 1) * Tile::SIZE - 2, (ty + 1) * Tile::SIZE - 2 - ty};
            gl->glScissor(region.x0, region.y0, region.x1 - region.x0 + 1, region.y1 - region.y0 + 1);
            gl->glClearColor(static_cast<float>(tx) / 255, static_cast<float>(ty) / 255, 1, 1);
            gl->glClear(GL_COLOR_BUFFER_BIT);
            session.MarkAhead(region);
            regions.push_back(region);
        }
    }
    gl->glDisable(GL_SCISSOR_TEST);
    session.End();
    for (const Gpu::TileRegion& r : regions) {
        for (int32_t y = 0; y < Tile::SIZE; ++y) {
            for (int32_t x = 0; x < Tile::SIZE; ++x) {
                const int32_t gx = r.tx * Tile::SIZE + x;
                const int32_t gy = r.ty * Tile::SIZE + y;
                const bool inside = gx >= r.x0 && gx <= r.x1 && gy >= r.y0 && gy <= r.y1;
                const Color32 expected = inside ? Color32(static_cast<uint8_t>(r.tx), static_cast<uint8_t>(r.ty), 255, 255)
                                                : Color32::Transparent();
                assert(r.tile->Data()[y * Tile::SIZE + x] == expected);
            }
        }
    }
    h.gpu.ReleaseIdleMemory();
    std::cout << "Teste volta longa: " << regions.size() << " ladrilhos em blocos, cada um com o seu trecho. OK\n";
}

void TestMemoryCeiling(Harness& h) {
    // Teto único: a memória simulada da vista ocupa tudo; o carimbo tem de recusar o traço.
    Gpu::Settings::SetTextureBytes(Gpu::Front::View, uint64_t{1} << 50);
    const Result refused = Paint(OilReal(120), &h.gpu);
    const QString reason = Gpu::Settings::CurrentStatus().stamp_reason;
    Gpu::Settings::SetTextureBytes(Gpu::Front::View, 0);
    assert(!refused.accelerated);
    assert(reason.contains(QStringLiteral("teto único")));
    std::cout << "Teste teto de memoria: unico para vista e pincelada. OK\n";
}

// A placa recusa o alvo da camada (sem memória): o traço vai para o processador, nada fica pela
// metade, e o traço seguinte, com a placa de volta, refaz a textura e sai igual ao de sempre.
void TestRefusedLayerTarget(Harness& h) {
    const Result expected = Paint(OilReal(120), &h.gpu);
    const Result by_cpu = Paint(OilReal(120), nullptr);
    h.gpu.ReleaseIdleMemory();
    Gpu::Context* context = Gpu::Context::Shared();
    context->RefuseTargetsForTest(true);
    for (int attempt = 0; attempt < 2; ++attempt) {   // a segunda não pode achar a textura "pronta"
        const Result refused = Paint(OilReal(120), &h.gpu);
        assert(!refused.accelerated && refused.pixels == by_cpu.pixels);
    }
    context->RefuseTargetsForTest(false);
    const Result back = Paint(OilReal(120), &h.gpu);
    assert(back.accelerated && back.pixels == expected.pixels);
    std::cout << "Teste alvo recusado: processador, sem textura pela metade, e a placa volta igual. OK\n";
}

// A memória da placa acaba no MEIO do traço: tudo que ele usa já foi pedido no começo, então ele
// termina igual. E se faltar só a memória da ferramenta (a camada já está lá), o traço inteiro vai
// para o processador, em vez de perder os carimbos.
void TestMemoryRunsOutMidStroke(Harness& h) {
    Gpu::Context* context = Gpu::Context::Shared();
    const auto paint = [&](bool runs_out) {
        h.gpu.ReleaseIdleMemory();
        const std::shared_ptr<Canvas> canvas = MakeSheet();
        BrushEngine engine;
        engine.SetParams(OilReal(420));
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        engine.SetDabAccelerator(&h.gpu);
        engine.BeginStroke(*canvas, PointAt(0));
        assert(engine.IsStrokeAccelerated());
        context->RefuseTargetsForTest(runs_out);
        for (int i = 1; i <= kStrokePoints; ++i) {
            engine.UpdateStroke(*canvas, PointAt(i));
        }
        engine.EndStroke(*canvas);
        context->RefuseTargetsForTest(false);
        return Flatten(*canvas);
    };
    assert(paint(true) == paint(false));

    const Result by_cpu = Paint(OilReal(420), nullptr);
    context->RefuseTargetsForTest(true);   // a camada e a cópia ficaram do traço anterior; o patch não
    const Result refused = Paint(OilReal(420), &h.gpu);
    context->RefuseTargetsForTest(false);
    assert(!refused.accelerated && refused.pixels == by_cpu.pixels);
    std::cout << "Teste memoria no meio do traco: nenhum carimbo se perde. OK\n";
}

// O traço não deixa trabalho sem limite na placa: carimbo pequeno junta até fechar um bloco, e com
// blocos demais o mais antigo é esperado.
void TestWorkQueueIsBounded() {
    Gpu::Context* context = Gpu::Context::Shared();
    assert(context && context->MakeCurrent());
    QOpenGLExtraFunctions* gl = context->Gl();
    Gpu::WorkQueue queue;
    queue.Submit(gl, Gpu::kWorkPixelsPerFence / 2);
    assert(queue.InFlight() == 0);
    queue.Submit(gl, Gpu::kWorkPixelsPerFence / 2);
    assert(queue.InFlight() == 1);
    queue.CloseBlock();   // a tela foi desenhada: o carimbo seguinte fecha o bloco
    queue.Submit(gl, 1);
    assert(queue.InFlight() == 2);
    for (int i = 0; i < 20; ++i) {
        queue.Submit(gl, Gpu::kWorkPixelsPerFence);
        assert(queue.InFlight() == Gpu::kMaxFencesInFlight);
    }
    queue.Clear(gl);
    assert(queue.InFlight() == 0);
    assert(gl->glGetError() == GL_NO_ERROR);
    std::cout << "Teste fila de trabalho da placa: limitada. OK\n";
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestShaderSources();
    Harness h;
    TestUnsupportedBrush(h);
    if (!TestSmudgeDeposit(h)) {
        std::cout << "GpuDab: OK (sem OpenGL)\n";
        return 0;
    }
    TestTipMix(h);
    TestPlainFinger(h);
    TestCarryInk(h);
    TestBlur(h);
    TestPaintModes(h);
    TestLockedAlphaAndSelection(h);
    TestSelectionEdited(h);
    TestStrokeArea(h);
    TestBlurEdge(h);
    TestEmptySheet(h);
    TestTilesHeldBetweenStrokes(h);
    TestIdleMemory(h);
    TestWarmUp();
    TestLongReadback(h);
    TestMemoryCeiling(h);
    TestRefusedLayerTarget(h);
    TestMemoryRunsOutMidStroke(h);
    TestWorkQueueIsBounded();
    std::cout << "GpuDab: OK\n";
    return 0;
}
