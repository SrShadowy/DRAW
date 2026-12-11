#include "brush/brush_builtin_tips.hpp"
#include "brush/brush_default_presets.hpp"
#include "brush/brush_engine.hpp"
#include "brush/color_mix.hpp"
#include "brush/smudge_source.hpp"
#include "io/brush_state_store.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>
#if defined(_OPENMP)
#include <omp.h>
#endif

using namespace Draw;

namespace {

const Color32 kBlue(0, 60, 200, 255);
const Color32 kYellow(255, 230, 0, 255);

bool IsGreen(Color32 c) { return c.g > c.r + 30 && c.g > c.b + 30; }

void PrintColor(const char* label, Color32 c) {
    std::cout << "  " << label << " = (" << int(c.r) << ", " << int(c.g) << ", " << int(c.b) << ", "
              << int(c.a) << ")\n";
}

// Amarelo à esquerda, azul à direita; um traço atravessa a fronteira.
Color32 SmudgeAcross(ColorMixMode mode) {
    Canvas canvas(400, 100, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 400; ++x) {
            canvas.ActiveLayer()->Grid().SetPixel(x, y, x < 200 ? kYellow : kBlue);
        }
    }
    BrushEngine engine;
    BrushParams params{};
    params.mode = BrushPaintMode::Smudge;
    params.mix_mode = mode;
    params.size = 40.0;
    params.persistence = 0.8;
    engine.SetParams(params);
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(150, 50), 1.0, 0.0, 0.0, 0.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(260, 50), 1.0, 0.0, 0.0, 16.0));
    engine.EndStroke(canvas);
    return canvas.ActiveLayer()->Grid().GetPixel(260, 50);   // frente do arraste, onde as cores se encontram
}

void TestMixColors() {
    std::cout << "[Teste 1] Mistura meio a meio nos tres espacos\n";
    const Color32 regular = MixColors(ColorMixMode::Regular, kBlue, kYellow, 0.5);
    const Color32 perceptual = MixColors(ColorMixMode::Perceptual, kBlue, kYellow, 0.5);
    const Color32 pigment = MixColors(ColorMixMode::Pigment, kBlue, kYellow, 0.5);
    PrintColor("normal    ", regular);
    PrintColor("perceptual", perceptual);
    PrintColor("pigmento  ", pigment);
    assert(!IsGreen(regular));
    assert(IsGreen(pigment));

    // Misturar uma cor consigo mesma nao pode mudar a cor.
    for (ColorMixMode mode : {ColorMixMode::Regular, ColorMixMode::Perceptual, ColorMixMode::Pigment}) {
        for (int r = 0; r < 256; r += 15) {
            for (int g = 0; g < 256; g += 15) {
                for (int b = 0; b < 256; b += 15) {
                    const Color32 c(r, g, b, 255);
                    const Color32 m = MixColors(mode, c, c, 0.5);
                    assert(std::abs(m.r - c.r) <= 1 && std::abs(m.g - c.g) <= 1 && std::abs(m.b - c.b) <= 1);
                }
            }
        }
    }
}

void TestSmudgeStroke() {
    std::cout << "[Teste 2] Dedo arrastando amarelo sobre azul\n";
    const Color32 regular = SmudgeAcross(ColorMixMode::Regular);
    const Color32 pigment = SmudgeAcross(ColorMixMode::Pigment);
    PrintColor("normal  ", regular);
    PrintColor("pigmento", pigment);
    assert(IsGreen(pigment));
    assert(!IsGreen(regular));
    assert(pigment.a == 255);
}

void TestOilPreset() {
    std::cout << "[Teste 3] Preset Oleo Real: tinta propria, textura e estado salvo\n";
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    const BrushPreset& oil = presets.back();
    assert(oil.id == "builtin_oil_pigment");
    assert(BrushTip::FromFile(oil.tip_image_path) == oil.params.custom_tip);
    assert(BrushTip::FromFile(oil.texture_path) == oil.params.texture);

    Canvas canvas(300, 120, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    BrushEngine engine;
    engine.SetParams(oil.params);
    engine.SetActiveColor(Color32(200, 30, 30, 255));
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(40, 60), 1.0, 0.0, 0.0, 0.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(260, 60), 1.0, 0.0, 0.0, 16.0));
    engine.EndStroke(canvas);
    int painted = 0;
    for (int y = 40; y < 80; ++y) {
        for (int x = 60; x < 120; ++x) {
            const Color32 c = canvas.ActiveLayer()->Grid().GetPixel(x, y);
            if (c.a > 128) {
                ++painted;
                assert(c.r > c.g && c.r > c.b);
            }
        }
    }
    std::cout << "  pixels pintados = " << painted << " de 2400\n";
    assert(painted > 400);

    const BrushStateRecord record = BrushStateStore::FromBrushParams(1, oil.params);
    BrushParams restored{};
    BrushStateStore::ApplyToBrushParams(record, restored);
    assert(restored.mix_mode == ColorMixMode::Pigment);
    assert(restored.smudge_paint > 0.15 && restored.smudge_paint < 0.17);

    // Registro antigo (reserved = 0) nao apaga o que o preset trouxe.
    BrushStateRecord old = record;
    old.reserved = 0;
    BrushParams kept = oil.params;
    BrushStateStore::ApplyToBrushParams(old, kept);
    assert(kept.mix_mode == ColorMixMode::Pigment && kept.smudge_paint == oil.params.smudge_paint);
}

// Borrão de Óleo: as cerdas e a tela do Óleo Real, sem tinta própria. Arrastar do amarelo para o
// azul deixa verde (pigmento) e nunca a cor ativa.
void TestOilSmudgePreset() {
    std::cout << "[Teste 3b] Preset Borrao de Oleo: textura do Oleo Real, mistura sem tinta propria\n";
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    const BrushPreset& oil = presets.back();
    const BrushPreset* smudge = nullptr;
    for (const BrushPreset& preset : presets) {
        if (preset.id == "builtin_oil_smudge") {
            smudge = &preset;
        }
    }
    assert(smudge != nullptr && smudge->is_builtin);
    assert(smudge->params.mode == BrushPaintMode::Smudge);
    assert(smudge->params.mix_mode == ColorMixMode::Pigment);
    assert(smudge->params.smudge_paint == 0.0);
    assert(smudge->params.smudge_tip_mix > 0.0);
    assert(smudge->params.custom_tip == oil.params.custom_tip);
    assert(smudge->params.texture == oil.params.texture);
    assert(smudge->tip_image_path == oil.tip_image_path && smudge->texture_path == oil.texture_path);

    constexpr int kWidth = 300;
    constexpr int kHeight = 160;
    constexpr int kBoundary = kWidth / 2;
    Canvas canvas(kWidth, kHeight, 300.0);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            canvas.ActiveLayer()->Grid().SetPixel(
                x, y, (x < kBoundary) ? Color32(255, 222, 20, 255) : Color32(28, 60, 225, 255));
        }
    }
    BrushEngine engine;
    engine.SetParams(smudge->params);
    engine.SetActiveColor(Color32(220, 0, 220, 255));   // magenta: não pode aparecer
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(40, 80), 1.0, 0.0, 0.0, 0.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(260, 80), 1.0, 0.0, 0.0, 16.0));
    engine.EndStroke(canvas);

    int green = 0;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const Color32 c = canvas.ActiveLayer()->Grid().GetPixel(x, y);
            assert(!(c.r > 150 && c.b > 150 && c.g < 100));
            if (x >= kBoundary && IsGreen(c)) {
                ++green;
            }
        }
    }
    std::cout << "  pixels verdes do lado azul = " << green << "\n";
    assert(green > 200);
}

// Passa `top` translúcido sobre um fundo `bottom` e devolve a cor no meio do traço.
Color32 PaintOver(BrushPaintMode brush, ColorMixMode mode, Color32 bottom, Color32 top) {
    Canvas canvas(200, 100, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 200; ++x) {
            canvas.ActiveLayer()->Grid().SetPixel(x, y, bottom);
        }
    }
    BrushEngine engine;
    BrushParams params{};
    params.mode = brush;
    params.mix_mode = mode;
    params.size = 40.0;
    params.density = 0.2;
    params.spacing = 0.2;
    params.color_blending = 0.5;
    params.persistence = 0.5;
    engine.SetParams(params);
    engine.SetActiveColor(top);
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(40, 50), 1.0, 0.0, 0.0, 0.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(160, 50), 1.0, 0.0, 0.0, 16.0));
    engine.EndStroke(canvas);
    return canvas.ActiveLayer()->Grid().GetPixel(100, 50);
}

void TestPaintingBrushes() {
    std::cout << "[Teste 4] Amarelo translucido sobre azul nos pinceis de pintura\n";
    for (BrushPaintMode brush : {BrushPaintMode::Color, BrushPaintMode::Brush, BrushPaintMode::WaterColor,
                                 BrushPaintMode::Marker}) {
        const Color32 regular = PaintOver(brush, ColorMixMode::Regular, kBlue, kYellow);
        const Color32 pigment = PaintOver(brush, ColorMixMode::Pigment, kBlue, kYellow);
        std::cout << " modo " << static_cast<int>(brush) << "\n";
        PrintColor("normal  ", regular);
        PrintColor("pigmento", pigment);
        assert(pigment.g > pigment.r + 30 && pigment.g > pigment.b);   // puxa para o verde
        assert(pigment.g - pigment.r > regular.g - regular.r);
        assert(pigment.a == 255);
    }
}

// F21f — pincel que carrega tinta: um traço de cor ativa vermelha atravessa uma faixa amarela já
// pintada sobre fundo azul. Carregando, a ponta leva o amarelo para fora da faixa; sem carregar, o
// traço depois da faixa é só a cor ativa.
Color32 PaintCarryAcrossBand(bool carry_ink, ColorMixMode mode, double persistence, double ink_charge) {
    constexpr int kWidth = 360;
    constexpr int kHeight = 120;
    constexpr int kBandLeft = 140;
    constexpr int kBandRight = 200;
    constexpr int kProbeX = 215;
    Canvas canvas(kWidth, kHeight, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const bool band = x >= kBandLeft && x < kBandRight;
            canvas.ActiveLayer()->Grid().SetPixel(x, y, band ? kYellow : kBlue);
        }
    }
    BrushParams params{};
    params.mode = BrushPaintMode::Color;
    params.size = 30.0;
    params.density = 0.85;
    params.hardness = 0.8;
    params.spacing = 0.15;
    params.persistence = persistence;
    params.carry_ink = carry_ink;
    params.ink_charge = ink_charge;
    params.mix_mode = mode;
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(Color32(240, 20, 20, 255));
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(40, 60), 1.0, 0.0, 0.0, 0.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(320, 60), 1.0, 0.0, 0.0, 16.0));
    engine.EndStroke(canvas);
    return canvas.ActiveLayer()->Grid().GetPixel(kProbeX, 60);
}

void TestCarryInkPickup() {
    std::cout << "[Teste 4b] Pincel que carrega tinta: pega a cor do canvas e mistura no espaco\n";
    // Sem o patch o traco e so a cor ativa; com ele a ponta leva o amarelo da faixa para fora.
    const Color32 flat = PaintCarryAcrossBand(false, ColorMixMode::Pigment, 0.9, 0.0);
    const Color32 regular = PaintCarryAcrossBand(true, ColorMixMode::Regular, 0.9, 0.0);
    const Color32 pigment = PaintCarryAcrossBand(true, ColorMixMode::Pigment, 0.9, 0.0);
    PrintColor("sem patch   ", flat);
    PrintColor("com, normal ", regular);
    PrintColor("com, pigmento", pigment);
    assert(flat.g < 60);                         // sem carga: vermelho ativo
    assert(regular.g > flat.g + 25);             // carregou o amarelo da faixa
    assert(pigment.g > flat.g + 25);
    assert(pigment.r > pigment.b + 20);          // ainda quente (vermelho + amarelo)
}

// Sem recarga a carga acaba ao longo do traco; com recarga a ponta se mantem carregada.
void TestCarryInkSpend() {
    std::cout << "[Teste 4c] Carga: gasta sem recarga, recarrega com ink_charge\n";
    const auto paint = [](double ink_charge) {
        Canvas canvas(500, 80, 300.0);
        BrushParams params{};
        params.mode = BrushPaintMode::Color;
        params.size = 20.0;
        params.density = 0.6;
        params.spacing = 0.1;
        params.persistence = 0.9;   // gasta devagar: da para ver a queda
        params.carry_ink = true;
        params.ink_charge = ink_charge;
        BrushEngine engine;
        engine.SetParams(params);
        engine.SetActiveColor(kYellow);
        engine.SetStabilizerLevel(0);
        engine.BeginStroke(canvas, StrokePoint(Vec2(40, 40), 1.0, 0.0, 0.0, 0.0));
        engine.UpdateStroke(canvas, StrokePoint(Vec2(460, 40), 1.0, 0.0, 0.0, 16.0));
        engine.EndStroke(canvas);
        return std::pair<int, int>{canvas.ActiveLayer()->Grid().GetPixel(45, 40).a,
                                   canvas.ActiveLayer()->Grid().GetPixel(440, 40).a};
    };
    const auto spent = paint(0.0);
    const auto recharged = paint(1.0);
    std::cout << "  sem recarga: inicio " << spent.first << ", fim " << spent.second
              << "; recarregando: inicio " << recharged.first << ", fim " << recharged.second << "\n";
    assert(spent.first > spent.second + 40);          // a carga acabou
    assert(recharged.second > spent.second + 40);     // a recarga repoe
    assert(recharged.second >= recharged.first - 10); // e nao cai ao longo do traco
}

std::vector<Color32> PaintMixStroke(const BrushParams& params, bool serial);

// Carimbo do patch de tinta dividido por linhas = serial, pixel a pixel (I8).
void TestCarryInkDeterministic() {
    std::cout << "[Teste 4d] Carregar tinta: paralelo = serial, pixel a pixel\n";
    BrushParams carry{};
    carry.mode = BrushPaintMode::Color;
    carry.mix_mode = ColorMixMode::Pigment;
    carry.size = 300.0;
    carry.density = 0.6;
    carry.persistence = 0.7;
    carry.carry_ink = true;
    carry.ink_charge = 0.3;
    carry.spacing = 0.1;
    assert(PaintMixStroke(carry, false) == PaintMixStroke(carry, true));
}

void TestInkPreset() {
    std::cout << "[Teste 4e] Preset Pincel de Tinta carrega tinta e mistura pigmento\n";
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    const BrushPreset* ink = nullptr;
    for (const BrushPreset& preset : presets) {
        if (preset.id == "builtin_ink_brush") {
            ink = &preset;
        }
    }
    assert(ink != nullptr && ink->is_builtin);
    assert(ink->params.carry_ink && ink->params.mode == BrushPaintMode::Color);
    assert(ink->params.mix_mode == ColorMixMode::Pigment && ink->params.ink_charge > 0.0);
}

// Cores variadas (muitas codificações distintas). `skip_tile_x` >= 0 deixa essa coluna de tiles vazia.
void FillVaried(Canvas& canvas, int w, int h, int skip_tile_x) {
    SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (x / Tile::SIZE == skip_tile_x) {
                continue;
            }
            grid.SetPixel(x, y, Color32(x % 256, (y * 5) % 256, (x * 7 + y) % 256, 255 - (x % 3)));
        }
    }
}

void TestCopyClampedRow() {
    std::cout << "[Teste 5] Linha copiada em bloco = pixel a pixel (bordas, tile ausente)\n";
    const int w = 600;
    const int h = 40;
    Canvas canvas(w, h, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    FillVaried(canvas, w, h, 1);   // pixels 256..511 sem tile
    const SmudgeTileView view = SmudgeTileView::Resolve(canvas.ActiveLayer()->Grid(), 0, 0, w - 1, h - 1);
    std::vector<Color32> row(900);
    for (int x0 : {-150, -1, 0, 100, 250, 500, 590}) {
        for (int count : {1, 7, 300, 900}) {
            for (int y : {0, 17, h - 1}) {
                view.CopyClampedRow(y, x0, count, w, row.data());
                for (int i = 0; i < count; ++i) {
                    assert(row[i] == view.At(std::clamp(x0 + i, 0, w - 1), y));
                }
            }
        }
    }
}

std::vector<Color32> PaintMixStroke(const BrushParams& params, bool serial) {
    const int w = 700;
    const int h = 400;
    Canvas canvas(w, h, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    FillVaried(canvas, w, h, -1);
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(Color32(200, 30, 30, 255));
    engine.SetStabilizerLevel(0);
    const auto paint = [&]() {
        engine.BeginStroke(canvas, StrokePoint(Vec2(150, 200), 1.0, 0.0, 0.0, 0.0));
        for (int i = 1; i <= 20; ++i) {
            const double t = i / 20.0;
            engine.UpdateStroke(canvas, StrokePoint(Vec2(150 + 400 * t, 200 + 30 * t), 0.8, 0.0, 0.0, 8.0 * i));
        }
        engine.EndStroke(canvas);
    };
#if defined(_OPENMP)
    if (serial) {
        // Dentro de uma região paralela ativa os carimbos de mistura não abrem threads.
        #pragma omp parallel num_threads(2)
        {
            #pragma omp single
            paint();
        }
    } else {
        paint();
    }
#else
    (void)serial;
    paint();
#endif
    std::vector<Color32> pixels;
    pixels.reserve(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            pixels.push_back(canvas.ActiveLayer()->Grid().GetPixel(x, y));
        }
    }
    return pixels;
}

// Arrasta um dedo de pigmento para baixo, em cima da divisa entre amarelo (esquerda) e azul (direita),
// e devolve a cor que ficou de cada lado perto do fim do traço. `steps` = 0 só encosta a ponta.
struct BoundaryDrag {
    Color32 left;
    Color32 right;
};

BoundaryDrag DragDownBoundary(double tip_mix, int steps) {
    constexpr int kSide = 300;
    constexpr int kBoundary = kSide / 2;
    Canvas canvas(kSide, kSide, 300.0);
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            canvas.ActiveLayer()->Grid().SetPixel(x, y, (x < kBoundary) ? kYellow : kBlue);
        }
    }
    BrushParams params{};
    params.mode = BrushPaintMode::Smudge;
    params.mix_mode = ColorMixMode::Pigment;
    params.size = 120.0;
    params.density = 1.0;
    params.persistence = 0.8;
    params.smudge_tip_mix = tip_mix;
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(Color32(220, 0, 220, 255));
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(kBoundary, 60), 1.0, 0.0, 0.0, 0.0));
    for (int i = 1; i <= steps; ++i) {
        engine.UpdateStroke(canvas, StrokePoint(Vec2(kBoundary, 60 + 180.0 * i / steps), 1.0, 0.0, 0.0, 8.0 * i));
    }
    engine.EndStroke(canvas);
    const int probe_y = (steps > 0) ? 220 : 60;
    return {canvas.ActiveLayer()->Grid().GetPixel(kBoundary - 35, probe_y),
            canvas.ActiveLayer()->Grid().GetPixel(kBoundary + 35, probe_y)};
}

// Mistura na ponta (smudge_tip_mix): as cores carregadas se misturam dentro da largura do pincel.
void TestTipMix() {
    std::cout << "[Teste 3c] Mistura na ponta: amarelo e azul arrastados lado a lado viram verde\n";
    constexpr int kDragSteps = 30;

    // Sem a mistura, cada lado da ponta leva a sua cor: nada de verde longe da divisa.
    const BoundaryDrag apart = DragDownBoundary(0.0, kDragSteps);
    PrintColor("sem mistura, esquerda", apart.left);
    PrintColor("sem mistura, direita ", apart.right);
    assert(!IsGreen(apart.left) && !IsGreen(apart.right));

    // Com a mistura, a ponta inteira leva o verde.
    const BoundaryDrag mixed = DragDownBoundary(1.0, kDragSteps);
    PrintColor("com mistura, esquerda", mixed.left);
    PrintColor("com mistura, direita ", mixed.right);
    assert(IsGreen(mixed.left) && IsGreen(mixed.right));

    // Só encostar a ponta não mistura: a mistura vem com a distância percorrida.
    const BoundaryDrag tapped = DragDownBoundary(1.0, 0);
    assert(tapped.left == kYellow && tapped.right == kBlue);

    // O resultado não depende de quantas threads somaram a cor média (I8).
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    BrushParams wide = presets.back().params;
    wide.size = 300.0;
    wide.smudge_tip_mix = 0.6;
    assert(PaintMixStroke(wide, false) == PaintMixStroke(wide, true));
}

void TestParallelMixStampMatchesSerial() {
    std::cout << "[Teste 6] Carimbo de mistura dividido por linhas = serial, pixel a pixel\n";
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    BrushParams oil = presets.back().params;   // dedo pigmento com tinta própria
    oil.size = 300.0;
    BrushParams brush{};
    brush.mode = BrushPaintMode::Brush;
    brush.mix_mode = ColorMixMode::Pigment;
    brush.size = 300.0;
    brush.density = 0.6;
    brush.color_blending = 0.5;
    brush.persistence = 0.5;
    for (const BrushParams& params : {oil, brush}) {
        const std::vector<Color32> parallel = PaintMixStroke(params, false);
        const std::vector<Color32> serial = PaintMixStroke(params, true);
        assert(parallel == serial);
        const Color32 untouched = parallel.front();
        const auto painted = std::count_if(parallel.begin(), parallel.end(),
                                           [&](Color32 c) { return c.r >= 150 && c.g < 120 && c != untouched; });
        std::cout << "  modo " << static_cast<int>(params.mode) << ": pixels avermelhados = " << painted << "\n";
        assert(painted > 10000);
    }
}

void TestPatchGrid() {
    std::cout << "[Teste 7] Grade do patch: teto de celulas e pesos bilineares\n";
    for (int32_t extent : {1, 51, 2048, 2049, 5004, 7075}) {
        const SmudgePatchGrid grid = SmudgePatchGrid::ForExtent(extent);
        assert(grid.cells <= kSmudgePatchMaxCells);
        assert(grid.PixelSide() >= extent && grid.PixelSide() - extent < grid.step);
        assert((grid.step == 1) == (extent <= kSmudgePatchMaxCells));
    }
    // step 3, 4 celulas: centros nos pixels 1, 4, 7, 10.
    const BilinearTap on_center = BilinearTap::At(4, 7, 3, 4);
    assert(on_center.i00 == 2 * 4 + 1 && on_center.tx == 0.0f && on_center.ty == 0.0f);
    const BilinearTap between = BilinearTap::At(5, 0, 3, 4);
    assert(between.i00 == 1 && between.i01 == 2 && std::abs(between.tx - 1.0f / 3.0f) < 1e-6f);
    assert(between.ty == 0.0f && between.i10 == between.i00);
    const BilinearTap last = BilinearTap::At(11, 11, 3, 4);
    assert(last.i00 == 15 && last.i11 == 15);
}

void FillHalves(Canvas& canvas, int w, int h, Color32 left, Color32 right) {
    SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            grid.SetPixel(x, y, x < w / 2 ? left : right);
        }
    }
}

void SmudgeGiant(Canvas& canvas, ColorMixMode mode, double y) {
    BrushEngine engine;
    BrushParams params{};
    params.mode = BrushPaintMode::Smudge;
    params.mix_mode = mode;
    params.size = 2200.0;   // patch 2203 px > kSmudgePatchMaxCells: step 2
    params.persistence = 0.8;
    engine.SetParams(params);
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(1150, y), 1.0, 0.0, 0.0, 0.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(1180, y), 1.0, 0.0, 0.0, 16.0));
    engine.EndStroke(canvas);
}

void TestGiantPatch() {
    std::cout << "[Teste 8] Dedo gigante: memoria limitada, cor preservada, arraste coerente\n";
    const int w = 2400;
    const int h = 300;
    Canvas canvas(w, h, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    FillHalves(canvas, w, h, kBlue, kBlue);

    SmudgeAccumulator accum;
    accum.Update(canvas.ActiveLayer()->Grid(), Vec2(1200, 150), 2203, w, h, 0.8);
    assert(accum.Step() == 2);
    assert(accum.CellCount() <= static_cast<size_t>(kSmudgePatchMaxCells) * kSmudgePatchMaxCells);
    const SmudgeInk ink = accum.Sample(1200, 150);
    assert(std::abs(ink.b - 200.0f) < 0.01f && std::abs(ink.a - 255.0f) < 0.01f);
    accum.Release();
    assert(accum.CellCount() == 0 && !accum.IsReady());

    // Cor uniforme: o dedo gigante (com mistura) não pode mudar a cor.
    SmudgeGiant(canvas, ColorMixMode::Pigment, 150);
    for (int x = 0; x < w; x += 7) {
        const Color32 c = canvas.ActiveLayer()->Grid().GetPixel(x, 150);
        assert(std::abs(c.r - kBlue.r) <= 1 && std::abs(c.g - kBlue.g) <= 1 && std::abs(c.b - kBlue.b) <= 1);
        assert(c.a == 255);
    }

    // Duas cores, dedo normal: cada canal fica entre as duas cores e a fronteira é arrastada.
    FillHalves(canvas, w, h, kYellow, kBlue);
    SmudgeGiant(canvas, ColorMixMode::Regular, 150);
    int moved = 0;
    for (int x = 0; x < w; ++x) {
        const Color32 c = canvas.ActiveLayer()->Grid().GetPixel(x, 150);
        assert(c.a == 255);
        assert(c.r <= kYellow.r && c.g >= kBlue.g - 1 && c.g <= kYellow.g + 1 && c.b <= kBlue.b + 1);
        if (x >= w / 2 && c != kBlue) {
            ++moved;
        }
    }
    std::cout << "  pixels azuis alcancados pelo amarelo = " << moved << "\n";
    assert(moved > 5);
}

} // namespace

int main(int, char**) {
    TestMixColors();
    TestSmudgeStroke();
    TestOilPreset();
    TestOilSmudgePreset();
    TestTipMix();
    TestPaintingBrushes();
    TestCarryInkPickup();
    TestCarryInkSpend();
    TestCarryInkDeterministic();
    TestInkPreset();
    TestCopyClampedRow();
    TestParallelMixStampMatchesSerial();
    TestPatchGrid();
    TestGiantPatch();
    std::cout << "OK\n";
    return 0;
}
