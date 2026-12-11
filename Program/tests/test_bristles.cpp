// F21g — cerdas: sub-carimbos determinísticos com cor e carga próprias. Sem cerdas (contagem 0), o
// traço é bit a bit o de antes; com cerdas, o leque abre com a pressão, desloca com a inclinação e
// cada cerda pega a cor da tela no ponto em que vai carimbar (amostrado antes de qualquer escrita).
#include "brush/brush_default_presets.hpp"
#include "brush/brush_engine.hpp"
#include "brush/brush_tip.hpp"
#include "canvas_pixel_hash.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <numbers>
#include <utility>
#include <vector>

using namespace Draw;

namespace {

const Color32 kRed(220, 20, 20, 255);
const Color32 kWhite(255, 255, 255, 255);
const Color32 kYellow(240, 220, 20, 255);
const Color32 kBlue(20, 60, 180, 255);

struct Painted {
    int min_x = 0;
    int max_x = -1;
    int min_y = 0;
    int max_y = -1;
    int count = 0;
    double centroid_x = 0.0;
};

Painted Measure(const Canvas& canvas) {
    Painted p;
    const SparseGrid& grid = canvas.ActiveLayer()->Grid();
    double weight = 0.0;
    for (int y = 0; y < canvas.Height(); ++y) {
        for (int x = 0; x < canvas.Width(); ++x) {
            const Color32 c = grid.GetPixel(x, y);
            if (c.a == 0) {
                continue;
            }
            if (p.count == 0) {
                p.min_x = p.max_x = x;
                p.min_y = p.max_y = y;
            } else {
                p.min_x = std::min(p.min_x, x);
                p.max_x = std::max(p.max_x, x);
                p.min_y = std::min(p.min_y, y);
                p.max_y = std::max(p.max_y, y);
            }
            ++p.count;
            const double w = static_cast<double>(c.a) / 255.0;
            p.centroid_x += static_cast<double>(x) * w;
            weight += w;
        }
    }
    if (weight > 0.0) {
        p.centroid_x /= weight;
    }
    return p;
}

Canvas MakeCanvas(int w, int h) {
    Canvas canvas(w, h, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    return canvas;
}

// Um único carimbo: o interpolador só estampa no primeiro UpdateStroke. Um deslocamento menor que
// o espaçamento gera exatamente um dab, no ponto pedido.
void PaintSingleDab(Canvas& canvas, const BrushParams& params, const StrokePoint& point, Color32 color) {
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, point);
    StrokePoint trigger = point;
    trigger.pos.x += 0.01;
    trigger.timestamp += 1.0;
    engine.UpdateStroke(canvas, trigger);
    engine.EndStroke(canvas);
}

// Parâmetros comuns: pressão não muda o diâmetro (min_size_ratio = 1) nem a densidade.
BrushParams DabParams() {
    BrushParams p{};
    p.mode = BrushPaintMode::Color;
    p.density = 1.0;
    p.min_density_ratio = 1.0;
    p.hardness = 1.0;
    p.spacing = 0.5;
    p.min_size_ratio = 1.0;
    return p;
}

void TestDefaultOff() {
    std::cout << "[Teste 1] Sem cerdas (contagem 0) o traco nao muda\n";
    BrushParams plain{};
    plain.mode = BrushPaintMode::Color;
    plain.size = 40.0;
    plain.spacing = 0.2;

    BrushParams disabled = plain;
    disabled.bristle_count = 0;
    disabled.bristle_spread = 0.1;
    disabled.bristle_width = 0.45;
    disabled.bristle_tilt = 1.0;
    assert(!UsesBristles(plain) && !UsesBristles(disabled));

    const auto paint = [](const BrushParams& params) {
        Canvas canvas = MakeCanvas(300, 160);
        BrushEngine engine;
        engine.SetParams(params);
        engine.SetActiveColor(kRed);
        engine.SetStabilizerLevel(0);
        engine.BeginStroke(canvas, StrokePoint(Vec2(30, 80), 1.0));
        for (int i = 1; i <= 12; ++i) {
            engine.UpdateStroke(canvas, StrokePoint(Vec2(30.0 + 20.0 * i, 80.0), 0.8, 0.0, 0.0, 8.0 * i));
        }
        engine.EndStroke(canvas);
        return TestHash::HashCanvasPixels(canvas);
    };
    assert(paint(plain) == paint(disabled));

    BrushParams smudge = plain;
    smudge.mode = BrushPaintMode::Smudge;
    smudge.bristle_count = 8;
    assert(!UsesBristles(smudge));   // dedo tem caminho próprio
    BrushParams color = plain;
    color.bristle_count = 8;
    assert(UsesBristles(color));
}

void TestPressureOpensFan() {
    std::cout << "[Teste 2] A pressao abre o leque de cerdas\n";
    BrushParams p = DabParams();
    p.size = 100.0;
    p.bristle_count = 3;
    p.bristle_spread = 1.0;
    p.bristle_width = 0.1;

    Canvas light = MakeCanvas(240, 240);
    PaintSingleDab(light, p, StrokePoint(Vec2(120, 120), 0.0), kRed);
    Canvas heavy = MakeCanvas(240, 240);
    PaintSingleDab(heavy, p, StrokePoint(Vec2(120, 120), 1.0), kRed);

    const int light_width = Measure(light).max_x - Measure(light).min_x;
    const int heavy_width = Measure(heavy).max_x - Measure(heavy).min_x;
    std::cout << "  largura com pressao 0 = " << light_width << ", com pressao 1 = " << heavy_width
              << "\n";
    assert(light_width > 0);
    assert(heavy_width > light_width + 30);
}

void TestTiltShiftsCluster() {
    std::cout << "[Teste 3] A inclinacao desloca o conjunto na direcao do azimute\n";
    BrushParams p = DabParams();
    p.size = 120.0;
    p.bristle_count = 1;
    p.bristle_spread = 0.0;
    p.bristle_width = 0.05;
    p.bristle_tilt = 1.0;
    const double tilt = std::numbers::pi / 2.0;

    Canvas flat = MakeCanvas(320, 220);
    PaintSingleDab(flat, p, StrokePoint(Vec2(100, 110), 1.0, 0.0, 0.0), kRed);
    Canvas tilted = MakeCanvas(320, 220);
    PaintSingleDab(tilted, p, StrokePoint(Vec2(100, 110), 1.0, tilt, 0.0), kRed);

    const double flat_x = Measure(flat).centroid_x;
    const double tilted_x = Measure(tilted).centroid_x;
    std::cout << "  centro sem inclinacao = " << flat_x << ", inclinado = " << tilted_x << "\n";
    assert(tilted_x > flat_x + 40.0);
}

void TestPerBristlePickup() {
    std::cout << "[Teste 4] Cada cerda pega a cor do canvas no proprio ponto\n";
    const auto paint = [](bool carry) {
        // Tela transparente com duas listras estreitas (amarela e azul). O carimbo ao lado espalha a
        // cor carregada para a area transparente; sem carga, tudo sai com a cor ativa (branco).
        Canvas canvas = MakeCanvas(500, 200);
        SparseGrid& grid = canvas.ActiveLayer()->Grid();
        for (int y = 0; y < 200; ++y) {
            for (int x = 180; x < 220; ++x) {
                grid.SetPixel(x, y, kYellow);
            }
            for (int x = 220; x < 260; ++x) {
                grid.SetPixel(x, y, kBlue);
            }
        }
        BrushParams p = DabParams();
        p.size = 200.0;
        p.bristle_count = 32;
        p.bristle_spread = 1.0;
        p.bristle_width = 0.1;
        p.bristle_tilt = 0.0;
        p.carry_ink = carry;
        p.ink_charge = 0.0;
        p.persistence = 0.0;
        p.color_blending = 1.0;
        p.dilution = 0.5;
        PaintSingleDab(canvas, p, StrokePoint(Vec2(260, 100), 1.0), kWhite);

        bool has_yellow = false;
        bool has_blue = false;
        for (int y = 0; y < 200; ++y) {
            for (int x = 0; x < 500; ++x) {
                if (x >= 180 && x < 260) {
                    continue;   // listras do fundo: não foram pintadas a partir de tela vazia
                }
                const Color32 c = grid.GetPixel(x, y);
                has_yellow = has_yellow || (c.a > 0 && c.r > 200 && c.g > 180 && c.b < 100);
                has_blue = has_blue || (c.a > 0 && c.b > 150 && c.r < 100);
            }
        }
        return std::pair<bool, bool>{has_yellow, has_blue};
    };
    const auto off = paint(false);
    const auto on = paint(true);
    std::cout << "  sem carga: amarelo=" << off.first << " azul=" << off.second
              << "; com carga: amarelo=" << on.first << " azul=" << on.second << "\n";
    assert(!off.first && !off.second);   // sem carga pinta so a cor ativa (branco)
    assert(on.first && on.second);       // cerdas de cada lado carregaram cores diferentes
}

void TestLoadSpendAndRecharge() {
    std::cout << "[Teste 5] A carga da cerda gasta sem recarga e volta com ink_charge\n";
    const auto paint = [](double ink_charge) {
        Canvas canvas = MakeCanvas(500, 80);
        BrushParams p = DabParams();
        p.size = 20.0;
        p.density = 0.6;
        p.spacing = 0.1;
        p.persistence = 0.5;
        p.bristle_count = 1;
        p.bristle_spread = 0.0;
        p.bristle_width = 0.5;
        p.bristle_tilt = 0.0;
        p.ink_charge = ink_charge;
        BrushEngine engine;
        engine.SetParams(p);
        engine.SetActiveColor(kRed);
        engine.SetStabilizerLevel(0);
        engine.BeginStroke(canvas, StrokePoint(Vec2(40, 40), 1.0));
        engine.UpdateStroke(canvas, StrokePoint(Vec2(455, 40), 1.0, 0.0, 0.0, 16.0));
        engine.EndStroke(canvas);
        const SparseGrid& grid = canvas.ActiveLayer()->Grid();
        return std::pair<int, int>{grid.GetPixel(40, 40).a, grid.GetPixel(455, 40).a};
    };
    const auto spent = paint(0.0);
    const auto recharged = paint(1.0);
    std::cout << "  sem recarga: inicio " << spent.first << ", fim " << spent.second
              << "; recarregando: inicio " << recharged.first << ", fim " << recharged.second << "\n";
    assert(spent.first > spent.second + 80);
    assert(recharged.second > spent.second + 80);
    assert(recharged.second >= recharged.first - 40);
}

// Cores variadas na tela: o hash do documento precisa ser o mesmo em serie e em paralelo (I8).
Canvas MakeVariedCanvas() {
    Canvas canvas = MakeCanvas(600, 400);
    SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int y = 0; y < 400; ++y) {
        for (int x = 0; x < 600; ++x) {
            grid.SetPixel(x, y, Color32(x % 256, (y * 3) % 256, (x * 5 + y) % 256, 255));
        }
    }
    return canvas;
}

uint64_t PaintBristleStroke(bool parallel) {
    Canvas canvas = MakeVariedCanvas();
    const auto paint = [&]() {
        BrushEngine engine;
        BrushParams p{};
        p.mode = BrushPaintMode::Color;
        p.size = 220.0;
        p.min_size_ratio = 0.5;
        p.density = 0.85;
        p.hardness = 0.8;
        p.spacing = 0.1;
        p.persistence = 0.6;
        p.carry_ink = true;
        p.ink_charge = 0.4;
        p.mix_mode = ColorMixMode::Pigment;
        p.bristle_count = 12;
        p.bristle_spread = 0.8;
        p.bristle_width = 0.5;
        p.bristle_tilt = 0.5;
        engine.SetParams(p);
        engine.SetActiveColor(Color32(200, 40, 40, 255));
        engine.SetStabilizerLevel(0);
        engine.BeginStroke(canvas, StrokePoint(Vec2(120, 200), 0.7, 0.3, 0.4, 0.0));
        for (int i = 1; i <= 20; ++i) {
            const double t = i / 20.0;
            engine.UpdateStroke(canvas,
                                StrokePoint(Vec2(120 + 360 * t, 200 + 30 * std::sin(t * 3.0)),
                                            0.5 + 0.4 * t, 0.3, 0.4, 9.0 * i));
        }
        engine.EndStroke(canvas);
    };
#if defined(_OPENMP)
    if (parallel) {
        #pragma omp parallel num_threads(2)
        {
            #pragma omp single
            paint();
        }
    } else {
        paint();
    }
#else
    (void)parallel;
    paint();
#endif
    return TestHash::HashCanvasPixels(canvas);
}

void TestDeterminism() {
    std::cout << "[Teste 6] Cerdas: serie = paralelo, pixel a pixel\n";
    const uint64_t a = PaintBristleStroke(false);
    const uint64_t b = PaintBristleStroke(false);
    assert(a == b);
    assert(a == PaintBristleStroke(true));
}

void TestPreset() {
    std::cout << "[Teste 7] Preset Cerdas: contagem, leque e carga ligados\n";
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    const BrushPreset* bristles = nullptr;
    for (const BrushPreset& preset : presets) {
        if (preset.id == "builtin_bristle_brush") {
            bristles = &preset;
        }
    }
    assert(bristles != nullptr && bristles->is_builtin);
    assert(bristles->params.bristle_count > 0 && UsesBristles(bristles->params));
    assert(bristles->params.mode == BrushPaintMode::Color);
    assert(bristles->params.carry_ink && bristles->params.ink_charge > 0.0);
    assert(bristles->params.bristle_spread >= 0.0 && bristles->params.bristle_spread <= 1.0);
    assert(bristles->params.bristle_width >= kMinBristleWidth &&
           bristles->params.bristle_width <= kMaxBristleWidth);
    assert(presets.back().id == "builtin_oil_pigment");   // o Óleo Real continua o último
}

// O lote ordenado (todas as cerdas do passo numa região paralela, por ladrilho) precisa dar o mesmo
// pixel do carimbo-a-carimbo. Hashes tirados do caminho carimbo-a-carimbo (2026-12-11), um por modo,
// mais os casos que dependem do conteúdo do ladrilho: cerda que cobre um ladrilho inteiro sobre tela
// vazia (atalho "estava vazio"), textura, alfa travado e borracha que esvazia o ladrilho.
struct OrderedCase {
    const char* name;
    uint64_t expected;
    BrushPaintMode mode;
    double size;
    double width;
    bool empty_canvas;
    bool texture;
    bool lock_alpha;
};

uint64_t PaintOrderedCase(const OrderedCase& c) {
    Canvas canvas = c.empty_canvas ? MakeCanvas(1400, 900) : MakeVariedCanvas();
    canvas.ActiveLayer()->SetLockTransparency(c.lock_alpha);
    BrushEngine engine;
    BrushParams p{};
    p.mode = c.mode;
    p.size = c.size;
    p.min_size_ratio = 0.5;
    p.density = 0.6;
    p.hardness = 0.7;
    p.spacing = 0.15;
    p.persistence = 0.5;
    p.carry_ink = true;
    p.ink_charge = 0.4;
    p.bristle_count = 9;
    p.bristle_spread = 0.9;
    p.bristle_width = c.width;
    p.bristle_tilt = 0.4;
    if (c.texture) {
        std::vector<uint8_t> mask(64 * 64);
        for (size_t i = 0; i < mask.size(); ++i) {
            mask[i] = static_cast<uint8_t>((i * 37) % 256);
        }
        p.texture = BrushTip::FromMask(64, 64, std::move(mask), "textura");
        p.texture_strength = 0.7;
    }
    engine.SetParams(p);
    engine.SetActiveColor(Color32(30, 160, 90, 255));
    engine.SetStabilizerLevel(0);
    const double span = c.empty_canvas ? 900.0 : 360.0;
    const double y = c.empty_canvas ? 450.0 : 200.0;
    engine.BeginStroke(canvas, StrokePoint(Vec2(120, y), 0.8, 0.2, 0.6, 0.0));
    for (int i = 1; i <= 14; ++i) {
        const double t = i / 14.0;
        engine.UpdateStroke(canvas, StrokePoint(Vec2(120 + span * t, y + 25 * std::sin(t * 4.0)),
                                                0.6 + 0.4 * t, 0.2, 0.6, 9.0 * i));
    }
    engine.EndStroke(canvas);
    return TestHash::HashCanvasPixels(canvas);
}

void TestOrderedBatchMatchesSequential() {
    std::cout << "[Teste 8] Lote ordenado das cerdas = carimbo a carimbo (hash por modo)\n";
    const OrderedCase cases[] = {
        {"color", 0x9ef47097850801c1ull, BrushPaintMode::Color, 260, 0.3, false, false, false},
        {"watercolor", 0x9ef47097850801c1ull, BrushPaintMode::WaterColor, 260, 0.3, false, false, false},
        {"marker", 0xb7ceb86541d4dbc1ull, BrushPaintMode::Marker, 260, 0.3, false, false, false},
        {"eraser", 0xf1c9064c6e5c62cbull, BrushPaintMode::Eraser, 260, 0.3, false, false, false},
        {"binary", 0x3e6a3acb58b2c0c1ull, BrushPaintMode::BinaryPen, 260, 0.3, false, false, false},
        {"full_tile_empty", 0x1f78063093cf0eeaull, BrushPaintMode::Color, 900, 0.8, true, false, false},
        {"texture", 0x398990702e88a3c1ull, BrushPaintMode::Color, 260, 0.3, false, true, false},
        {"lock_alpha", 0x9ef47097850801c1ull, BrushPaintMode::Color, 260, 0.3, false, false, true},
        {"eraser_full_tile", 0x206009573c806167ull, BrushPaintMode::Eraser, 900, 0.8, false, false, false},
    };
    for (const OrderedCase& c : cases) {
        const uint64_t got = PaintOrderedCase(c);
        if (got != c.expected) {
            std::cout << "  " << c.name << ": 0x" << std::hex << got << " != 0x" << c.expected << std::dec << "\n";
        }
        assert(got == c.expected);
    }
}

} // namespace

int main(int, char**) {
    TestDefaultOff();
    TestPressureOpensFan();
    TestTiltShiftsCluster();
    TestPerBristlePickup();
    TestLoadSpendAndRecharge();
    TestDeterminism();
    TestPreset();
    TestOrderedBatchMatchesSequential();
    std::cout << "OK\n";
    return 0;
}
