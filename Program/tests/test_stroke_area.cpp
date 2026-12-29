// F65 — borracha que não atravessa as linhas: a área é a fechada pelas camadas de referência onde o
// traço começou. O desenho de prova é o do pedido: um borrão, dois retângulos de linha que se cruzam
// e a borracha passando reto por tudo.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "canvas_pixel_hash.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <utility>

using namespace Draw;

namespace {

constexpr int kSheet = 600;
constexpr int kRow = 300;            // a altura por onde a borracha passa
constexpr int kLineWidth = 4;
constexpr double kEraserPx = 40;
constexpr Color32 kPaint(20, 20, 20, 255);
constexpr Color32 kLine(40, 90, 230, 255);
constexpr Color32 kSoftEdge(40, 90, 230, 90);

// Os dois retângulos (semiabertos, medidos por fora): eles se cruzam entre x = 250 e x = 350.
const RectI kLeftBox(120, 200, 350, 400);
const RectI kRightBox(250, 240, 480, 440);

void DrawFrame(Layer& layer, const RectI& box) {
    for (int y = box.y0 - 1; y <= box.y1; ++y) {
        for (int x = box.x0 - 1; x <= box.x1; ++x) {
            const int depth = std::min({x - box.x0, box.x1 - 1 - x, y - box.y0, box.y1 - 1 - y});
            if (depth >= 0 && depth < kLineWidth) {
                layer.Grid().SetPixel(x, y, kLine);
            } else if ((depth == -1 || depth == kLineWidth) && layer.Grid().GetPixel(x, y).a == 0) {
                layer.Grid().SetPixel(x, y, kSoftEdge);   // a borda suave dos dois lados da linha
            }
        }
    }
}

struct Sheet {
    Canvas canvas{kSheet, kSheet, 72.0};
    int paint_id = 0;

    explicit Sheet(bool with_reference = true) {
        Layer* paint = canvas.ActiveLayer();
        paint_id = paint->Id();
        for (int y = 0; y < kSheet; ++y) {
            for (int x = 0; x < kSheet; ++x) {
                paint->Grid().SetPixel(x, y, kPaint);
            }
        }
        const LayerPtr lines = canvas.AddLayer("Linhas");
        DrawFrame(*lines, kLeftBox);
        DrawFrame(*lines, kRightBox);
        lines->SetReference(with_reference);
    }

    void Erase(Vec2 from, Vec2 to, bool stay_in_area, int layer_id) {
        BrushParams params;
        params.mode = BrushPaintMode::Eraser;
        params.size = kEraserPx;
        params.hardness = 1;
        params.stay_in_area = stay_in_area;
        BrushEngine engine;
        engine.SetStabilizerLevel(0);
        engine.SetParams(params);
        engine.SetTargetLayerId(layer_id);
        engine.BeginStroke(canvas, StrokePoint(from, 1.0, 0.0, 0.0, 0.0));
        engine.UpdateStroke(canvas, StrokePoint(to, 1.0, 0.0, 0.0, 20.0));
        engine.EndStroke(canvas);
    }
    void Erase(Vec2 from, Vec2 to, bool stay_in_area = true) { Erase(from, to, stay_in_area, paint_id); }

    [[nodiscard]] int Alpha(int x, int y = kRow) { return canvas.FindLayerById(paint_id)->Grid().GetPixel(x, y).a; }
};

const Vec2 kOutsideLeft(40, kRow);
const Vec2 kOutsideRight(560, kRow);

void TestOutsideStrokeSparesTheShapes() {
    std::cout << "[1] comecou fora: apaga fora e poupa os dois retangulos\n";
    Sheet sheet;
    sheet.Erase(kOutsideLeft, kOutsideRight);
    assert(sheet.Alpha(60) == 0 && sheet.Alpha(520) == 0);
    for (int x = kLeftBox.x0 + kLineWidth; x < kRightBox.x1 - kLineWidth; ++x) {
        assert(sheet.Alpha(x) == 255);   // inclusive a parte que os dois dividem
    }
    // Encostado na linha não sobra franja: apaga por baixo da borda suave e do começo da linha.
    assert(sheet.Alpha(kLeftBox.x0 - 1) == 0 && sheet.Alpha(kLeftBox.x0) == 0);
    assert(sheet.Alpha(kRightBox.x1) == 0);
    assert(sheet.Alpha(60, kRow - 60) == 255);   // fora do alcance do pincel
}

void TestInsideStrokeStaysInside() {
    std::cout << "[2] comecou dentro: nao sai da area\n";
    Sheet sheet;
    sheet.Erase(Vec2(180, kRow), kOutsideLeft);
    assert(sheet.Alpha(180) == 0 && sheet.Alpha(kLeftBox.x0 + kLineWidth) == 0);
    assert(sheet.Alpha(kLeftBox.x0 - 1) == 255 && sheet.Alpha(60) == 255);
    // Cada área vale sozinha: a que os dois dividem é outra.
    Sheet crossing;
    crossing.Erase(Vec2(180, kRow), kOutsideRight);
    assert(crossing.Alpha(240) == 0 && crossing.Alpha(300) == 255 && crossing.Alpha(420) == 255);
}

void TestStartOnTheLine() {
    std::cout << "[3] comecou em cima da linha: vale o vazio mais perto\n";
    Sheet sheet;
    sheet.Erase(Vec2(kLeftBox.x0 + 0.5, kRow), kOutsideRight);
    assert(sheet.Alpha(kLeftBox.x0 - 10) == 0);
    assert(sheet.Alpha(200) == 255);
}

void TestOffMeansTheOldStroke() {
    std::cout << "[4] desligada, ou sem camada de referencia: os pixels de sempre\n";
    Sheet off;
    off.Erase(kOutsideLeft, kOutsideRight, false);
    assert(off.Alpha(200) == 0 && off.Alpha(300) == 0);
    Sheet no_reference(false);
    no_reference.Erase(kOutsideLeft, kOutsideRight, true);
    assert(TestHash::HashCanvasPixels(off.canvas) == TestHash::HashCanvasPixels(no_reference.canvas));
}

void TestReferenceLayerKeepsItsLine() {
    std::cout << "[5] apagando a propria camada de referencia, a linha fica\n";
    Sheet sheet;
    const int lines_id = sheet.canvas.GetLayer(1)->Id();
    const uint64_t before = TestHash::HashCanvasPixels(sheet.canvas);
    Layer* lines = sheet.canvas.FindLayerById(lines_id);
    lines->Grid().SetPixel(60, kRow, Color32(0, 0, 0, 20));   // sujeira clara solta fora
    sheet.Erase(kOutsideLeft, kOutsideRight, true, lines_id);
    assert(lines->Grid().GetPixel(60, kRow).a == 0);
    assert(TestHash::HashCanvasPixels(sheet.canvas) == before);
}

void TestCombinesWithTheUserSelection() {
    std::cout << "[6] soma com a selecao da pessoa, sem mexer nela\n";
    for (const bool as_mask : {false, true}) {
        Sheet sheet;
        const RectI band(30, 280, 200, 320);
        Selection selection;
        if (as_mask) {
            selection.SelectPolygon({Vec2(band.x0, band.y0), Vec2(band.x1, band.y0), Vec2(band.x1, band.y1),
                                     Vec2(band.x0, band.y1)}, kSheet, kSheet);
        } else {
            selection.SelectRect(band);
        }
        sheet.canvas.GetSelection() = selection;
        const uint64_t revision = sheet.canvas.GetSelection().Revision();
        sheet.Erase(kOutsideLeft, kOutsideRight);
        assert(sheet.Alpha(60) == 0);
        assert(sheet.Alpha(25) == 255 && sheet.Alpha(180) == 255 && sheet.Alpha(520) == 255);
        assert(sheet.canvas.GetSelection().Revision() == revision);
    }
    // Seleção inteira dentro de um retângulo e traço começando fora: não sobra nada para apagar.
    Sheet sheet;
    sheet.canvas.GetSelection().SelectRect(RectI(150, 250, 220, 350));
    const uint64_t before = TestHash::HashCanvasPixels(sheet.canvas);
    sheet.Erase(kOutsideLeft, kOutsideRight);
    assert(TestHash::HashCanvasPixels(sheet.canvas) == before);
}

void TestStrokeFromOutsideTheSheet() {
    std::cout << "[7] comecou fora da folha: entra pela beirada\n";
    Sheet sheet;
    sheet.Erase(Vec2(-15, kRow), kOutsideRight);
    assert(sheet.Alpha(60) == 0 && sheet.Alpha(200) == 255);
}

void TestNextStrokeForgetsTheArea() {
    std::cout << "[8] o traco seguinte calcula a area dele\n";
    Sheet sheet;
    sheet.Erase(kOutsideLeft, kOutsideRight);
    sheet.Erase(Vec2(180, kRow), Vec2(200, kRow));
    assert(sheet.Alpha(190) == 0 && sheet.Alpha(300) == 255);
}

// O caso relatado: borracha macia e bem maior que a área do meio, esfregada para todos os lados a partir
// dela, com estabilizador. Só o meio some.
void TestBigSoftEraserFromTheMiddle() {
    std::cout << "[9] borracha macia de 105 px esfregada a partir do meio: so o meio some\n";
    Sheet sheet;
    BrushParams params;
    params.mode = BrushPaintMode::Eraser;
    params.size = 105;
    params.hardness = 0.78;
    params.stay_in_area = true;
    BrushEngine engine;
    engine.SetStabilizerLevel(12);
    engine.SetParams(params);
    engine.SetTargetLayerId(sheet.paint_id);
    double time_ms = 0;
    engine.BeginStroke(sheet.canvas, StrokePoint(Vec2(300, 320), 1.0, 0.0, 0.0, time_ms));
    for (const Vec2 to : {Vec2(200, 320), Vec2(420, 300), Vec2(300, 460), Vec2(300, 180), Vec2(300, 320)}) {
        engine.UpdateStroke(sheet.canvas, StrokePoint(to, 1.0, 0.0, 0.0, time_ms += 100));
    }
    engine.EndStroke(sheet.canvas);
    assert(sheet.Alpha(300, 320) == 0);
    const RectI middle(kRightBox.x0 - 1, kRightBox.y0 - 1, kLeftBox.x1 + 1, kLeftBox.y1 + 1);
    for (int y = 0; y < kSheet; ++y) {
        for (int x = 0; x < kSheet; ++x) {
            assert(middle.Contains(x, y) || sheet.Alpha(x, y) == 255);
        }
    }
}

// Só com DRAW_STROKE_AREA_BENCH: o preço no começo do traço, com o fora do desenho quase do tamanho da folha.
void MeasureStrokeStart() {
    if (!std::getenv("DRAW_STROKE_AREA_BENCH")) {
        return;
    }
    constexpr int kStep = 400;
    for (const auto& [width, height] : {std::pair{1920, 1080}, {4000, 3000}, {9999, 9999}}) {
        Canvas canvas(width, height, 72.0);
        const int id = canvas.ActiveLayer()->Id();
        const LayerPtr lines = canvas.AddLayer("Linhas");
        lines->SetReference(true);
        constexpr int kSide = kStep * 3 / 5;
        for (int y = kStep / 4; y + kSide < height; y += kStep) {
            for (int x = kStep / 4; x + kSide < width; x += kStep) {
                DrawFrame(*lines, RectI(x, y, x + kSide, y + kSide));
            }
        }
        for (const bool on : {false, true}) {
            BrushParams params;
            params.mode = BrushPaintMode::Eraser;
            params.size = kEraserPx;
            params.stay_in_area = on;
            BrushEngine engine;
            engine.SetParams(params);
            engine.SetTargetLayerId(id);
            const auto t0 = std::chrono::steady_clock::now();
            engine.BeginStroke(canvas, StrokePoint(Vec2(5, 5), 1.0, 0.0, 0.0, 0.0));
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            engine.EndStroke(canvas);
            std::cout << width << "x" << height << ", " << (on ? "ligada" : "desligada") << ": " << ms
                      << " ms no comeco do traco\n";
        }
    }
}

} // namespace

int main(int, char**) {
    TestOutsideStrokeSparesTheShapes();
    TestInsideStrokeStaysInside();
    TestStartOnTheLine();
    TestOffMeansTheOldStroke();
    TestReferenceLayerKeepsItsLine();
    TestCombinesWithTheUserSelection();
    TestStrokeFromOutsideTheSheet();
    TestNextStrokeForgetsTheArea();
    TestBigSoftEraserFromTheMiddle();
    MeasureStrokeStart();
    std::cout << "OK\n";
    return 0;
}
