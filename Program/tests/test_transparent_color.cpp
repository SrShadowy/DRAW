// Cor transparente no pincel: o traço apaga com a ponta do próprio pincel, pelo caminho da borracha.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "canvas_pixel_hash.hpp"

#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWidth = 200;
constexpr int kHeight = 100;
constexpr int kStrokeY = 50;
constexpr int kStrokeX0 = 40;
constexpr int kStrokeX1 = 160;
constexpr int kStrokeStepPx = 4;
constexpr int kStrokeMidX = 100;
constexpr int kFarY = 5;   // fora do alcance do traço (raio 10 em volta de y = 50)
constexpr double kBrushSize = 20;
const Color32 kPaint(30, 120, 220, 255);
const Color32 kInk(220, 40, 40, 255);

void FillCanvas(Canvas& canvas) {
    SparseGrid& grid = canvas.GetLayer(0)->Grid();
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            grid.SetPixel(x, y, kPaint);
        }
    }
}

BrushParams Brush(BrushPaintMode mode) {
    BrushParams p;
    p.mode = mode;
    p.size = kBrushSize;
    p.hardness = 1;
    p.density = 1;
    return p;
}

void Stroke(BrushEngine& engine, Canvas& canvas) {
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(kStrokeX0, kStrokeY), 1.0, 0, 0, 1));
    for (int x = kStrokeX0 + kStrokeStepPx; x <= kStrokeX1; x += kStrokeStepPx) {
        engine.UpdateStroke(canvas, StrokePoint(Vec2(x, kStrokeY), 1.0, 0, 0, 1 + x));
    }
    engine.EndStroke(canvas);
}

Color32 PixelAt(const Canvas& canvas, int x, int y) {
    return canvas.GetLayer(0)->Grid().GetPixel(x, y);
}

// O mesmo traço feito pela borracha, com os mesmos parâmetros.
uint64_t EraserReferenceHash(BrushPaintMode mode) {
    Canvas canvas(kWidth, kHeight, 72);
    FillCanvas(canvas);
    BrushParams eraser = Brush(mode);
    eraser.mode = BrushPaintMode::Eraser;
    BrushEngine engine;
    engine.SetParams(eraser);
    engine.SetActiveColor(kInk);
    Stroke(engine, canvas);
    return TestHash::HashCanvasPixels(canvas);
}

void TestPaintModesErase() {
    std::cout << "[1] cor transparente apaga igual a borracha nos modos que pintam com a cor\n";
    const BrushPaintMode modes[] = {BrushPaintMode::Color, BrushPaintMode::Brush,
                                    BrushPaintMode::WaterColor, BrushPaintMode::Marker};
    for (const BrushPaintMode mode : modes) {
        Canvas canvas(kWidth, kHeight, 72);
        FillCanvas(canvas);
        BrushEngine engine;
        engine.SetParams(Brush(mode));
        engine.SetActiveColor(Color32::Transparent());
        Stroke(engine, canvas);

        assert(PixelAt(canvas, kStrokeMidX, kStrokeY).a == 0);
        assert(PixelAt(canvas, kStrokeMidX, kFarY) == kPaint);
        assert(TestHash::HashCanvasPixels(canvas) == EraserReferenceHash(mode));
        // O pincel continua sendo o que foi escolhido: quem lê os parâmetros (painel, preset, coop,
        // gravação) não vê uma borracha.
        assert(engine.Params().mode == mode);
    }
}

void TestOrderOfSetters() {
    std::cout << "[2] vale escolher a cor antes ou depois do pincel\n";
    Canvas canvas(kWidth, kHeight, 72);
    FillCanvas(canvas);
    BrushEngine engine;
    engine.SetActiveColor(Color32::Transparent());
    engine.SetParams(Brush(BrushPaintMode::Color));
    Stroke(engine, canvas);
    assert(TestHash::HashCanvasPixels(canvas) == EraserReferenceHash(BrushPaintMode::Color));
}

void TestBackToColor() {
    std::cout << "[3] voltando para uma cor, o pincel volta a pintar\n";
    Canvas canvas(kWidth, kHeight, 72);
    BrushEngine engine;
    engine.SetParams(Brush(BrushPaintMode::Color));
    engine.SetActiveColor(Color32::Transparent());
    Stroke(engine, canvas);
    Canvas empty(kWidth, kHeight, 72);
    assert(TestHash::HashCanvasPixels(canvas) == TestHash::HashCanvasPixels(empty));   // nada a apagar

    engine.SetActiveColor(kInk);
    Stroke(engine, canvas);
    assert(PixelAt(canvas, kStrokeMidX, kStrokeY) == kInk);
}

void TestBinaryPenErases() {
    std::cout << "[4] caneta binaria com transparente apaga sem serrilhado suave\n";
    Canvas canvas(kWidth, kHeight, 72);
    FillCanvas(canvas);
    BrushEngine engine;
    engine.SetParams(Brush(BrushPaintMode::BinaryPen));
    engine.SetActiveColor(Color32::Transparent());
    Stroke(engine, canvas);
    assert(PixelAt(canvas, kStrokeMidX, kStrokeY).a == 0);
    assert(engine.Params().mode == BrushPaintMode::BinaryPen);
    for (int y = 0; y < kHeight; ++y) {
        const uint8_t alpha = PixelAt(canvas, kStrokeMidX, y).a;
        assert(alpha == 0 || alpha == kPaint.a);
    }
}

uint64_t BlurHash(Color32 color) {
    Canvas canvas(kWidth, kHeight, 72);
    FillCanvas(canvas);
    for (int x = 0; x < kWidth; ++x) {
        canvas.GetLayer(0)->Grid().SetPixel(x, kStrokeY, kInk);   // algo para o desfoque espalhar
    }
    BrushEngine engine;
    engine.SetParams(Brush(BrushPaintMode::Blur));
    engine.SetActiveColor(color);
    Stroke(engine, canvas);
    return TestHash::HashCanvasPixels(canvas);
}

void TestBlurKeepsMode() {
    std::cout << "[5] desfoque nao usa a cor: transparente nao o transforma em borracha\n";
    assert(BlurHash(Color32::Transparent()) == BlurHash(kInk));
}

} // namespace

int main(int, char**) {
    TestPaintModesErase();
    TestOrderOfSetters();
    TestBackToColor();
    TestBinaryPenErases();
    TestBlurKeepsMode();
    std::cout << "OK\n";
    return 0;
}
