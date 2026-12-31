#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr double kStrokeLen = 150.0;   // traco 150 -> 300

StrokePoint P(double x, double y, double t) {
    return StrokePoint(Vec2(x, y), 1.0, 0.0, 0.0, t);
}

// Lado direito azul opaco, ou transparente quando `right_empty`.
void Setup(Canvas& canvas, bool right_empty) {
    Layer* layer = canvas.ActiveLayer();
    for (int y = 0; y < 200; ++y) {
        for (int x = 0; x < 400; ++x) {
            if (x < 200) {
                layer->Grid().SetPixel(x, y, Color32(220, 20, 20, 255));
            } else if (!right_empty) {
                layer->Grid().SetPixel(x, y, Color32(20, 20, 220, 255));
            }
        }
    }
}

// Maior x (>= 200) onde o vermelho ainda domina: mede a "frente de arraste" do dedo.
struct Trace {
    std::vector<Color32> row;

    [[nodiscard]] Color32 At(int x) const { return row[static_cast<size_t>(x)]; }

    [[nodiscard]] int DragFront() const {
        int front = 200;
        for (int x = 200; x < 340; ++x) {
            if (At(x).r > 100) {
                front = x;
            }
        }
        return front;
    }
};

Trace RunStroke(BrushPaintMode mode, double persistence, double size, bool right_empty = false) {
    Canvas canvas(400, 200, 300.0);
    Setup(canvas, right_empty);

    BrushEngine engine;
    BrushParams params{};
    params.mode = mode;
    params.size = size;
    params.density = 1.0;
    params.min_density_ratio = 1.0;
    params.persistence = persistence;
    params.spacing = 0.05;
    params.hardness = 0.5;
    engine.SetParams(params);
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.SetStabilizerLevel(0);

    engine.BeginStroke(canvas, P(150, 100, 0));
    for (int i = 1; i <= 60; ++i) {
        engine.UpdateStroke(canvas, P(150 + kStrokeLen * i / 60.0, 100, i * 16.0));
        while (engine.StepCatchUp(canvas)) {}
    }
    engine.EndStroke(canvas);

    Trace trace;
    trace.row.resize(400);
    for (int x = 0; x < 400; ++x) {
        trace.row[static_cast<size_t>(x)] = canvas.ActiveLayer()->Grid().GetPixel(x, 100);
    }
    return trace;
}

void Dump(const char* label, const Trace& t) {
    std::printf("  %-18s", label);
    for (int x : {190, 210, 220, 240, 260, 280, 300, 320}) {
        const Color32 c = t.At(x);
        std::printf(" x%d=(%3d,%3d,%3d,%3d)", x, c.r, c.g, c.b, c.a);
    }
    std::printf(" frente=%d\n", t.DragFront());
    std::fflush(stdout);
}

} // namespace

static void TestDirectionAndProgressiveMix() {
    std::cout << "[Teste 1] Vermelho arrastado para o azul e misturando ate virar azul..." << std::endl;
    const Trace t = RunStroke(BrushPaintMode::Smudge, 0.7, 40.0);
    Dump("Smudge size=40", t);

    assert(t.At(190).r >= 200);                         // o azul NAO invade o vermelho
    assert(t.At(220).r > 100 && t.At(220).b < 150);     // vermelho deslocado para a direita
    // Mistura progressiva: a fracao de vermelho cai ao longo do traco...
    assert(t.At(220).r >= t.At(240).r);
    assert(t.At(240).r >= t.At(260).r);
    assert(t.At(260).r >= t.At(280).r);
    assert(t.At(260).r > 40 && t.At(260).b > 40);       // ... passando por uma mistura real ...
    assert(t.At(280).r > 40 && t.At(280).b > 40);
    assert(t.At(300).b > 180);                          // ... ate borrar totalmente no azul
    for (int x = 190; x <= 320; ++x) {
        assert(t.At(x).a == 255);                       // opaco sobre opaco continua opaco
    }
}

static void TestFadeIntoTransparent() {
    std::cout << "[Teste 2] Arrastado para o vazio, degrada ate ficar transparente..." << std::endl;
    const Trace t = RunStroke(BrushPaintMode::Smudge, 0.7, 40.0, /*right_empty=*/true);
    Dump("Smudge -> vazio", t);

    assert(t.At(190).a > 200);                          // origem continua coberta
    assert(t.At(220).a > 100);                          // espalhou para o transparente
    assert(t.At(220).r > 150 && t.At(220).b < 60);      // com a cor arrastada (vermelho)
    assert(t.At(220).a >= t.At(240).a);                 // a quantidade cai ao longo do traco
    assert(t.At(240).a >= t.At(260).a);
    assert(t.At(260).a >= t.At(280).a);
    assert(t.At(300).a < 20);                           // ... ate (quase) sumir
    assert(t.At(330).a == 0);                           // e nada alem do alcance da ponta
}

// Pincel grande com spacing do preset: cada dab andava ~22 px e deixava uma copia-fantasma da borda
// arrastada (faixas verticais). O degrade precisa ser liso: variacao total ~ queda total.
static void TestNoBandingOnLargeBrush() {
    std::cout << "[Teste 6] Pincel grande nao desenha faixas por dab..." << std::endl;
    constexpr int kW = 1000;
    constexpr int kBlock = 8;
    Canvas canvas(kW, 300, 300.0);
    Layer* layer = canvas.ActiveLayer();
    for (int y = 0; y < 300; ++y) {
        for (int x = 0; x < 300; ++x) {
            layer->Grid().SetPixel(x, y, Color32(50, 20, 255, 255));
        }
    }
    BrushEngine engine;
    BrushParams params{};
    params.mode = BrushPaintMode::Smudge;
    params.size = 240.0;
    params.density = 0.9;
    params.min_density_ratio = 1.0;
    params.hardness = 0.4;
    params.persistence = 0.9;
    params.spacing = 0.08;
    engine.SetParams(params);
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, P(200, 150, 0));
    for (int i = 1; i <= 100; ++i) {
        engine.UpdateStroke(canvas, P(200 + 600.0 * i / 100.0, 150, i * 16.0));
        while (engine.StepCatchUp(canvas)) {}
    }
    engine.EndStroke(canvas);

    std::vector<double> blocks;
    for (int x0 = 300; x0 + kBlock <= kW; x0 += kBlock) {
        double sum = 0.0;
        for (int x = x0; x < x0 + kBlock; ++x) {
            sum += layer->Grid().GetPixel(x, 150).a;
        }
        blocks.push_back(sum / kBlock);
    }
    double total_variation = 0.0;
    for (size_t i = 1; i < blocks.size(); ++i) {
        total_variation += std::abs(blocks[i] - blocks[i - 1]);
    }
    const double drop = blocks.front() - blocks.back();
    std::printf("  queda=%.1f variacao_total=%.1f razao=%.2f\n", drop, total_variation,
                total_variation / std::max(1.0, drop));
    assert(drop > 150.0);                        // espalhou e degradou ate sumir
    assert(total_variation < drop * 1.15);       // sem dente de serra
}

static void TestScaleMonotonicity() {
    std::cout << "[Teste 3] Tamanho muda a MAGNITUDE, nao a natureza do arraste..." << std::endl;
    const Trace small = RunStroke(BrushPaintMode::Smudge, 0.7, 10.0);
    const Trace medium = RunStroke(BrushPaintMode::Smudge, 0.7, 40.0);
    const Trace large = RunStroke(BrushPaintMode::Smudge, 0.7, 100.0);
    Dump("size=10", small);
    Dump("size=40", medium);
    Dump("size=100", large);

    assert(small.DragFront() <= medium.DragFront());
    assert(medium.DragFront() <= large.DragFront());
    assert(medium.DragFront() > 200);   // o pincel medio PRECISA arrastar
}

static void TestPersistenceControlsReach() {
    std::cout << "[Teste 4] Persistencia alta leva a tinta mais longe..." << std::endl;
    const Trace low = RunStroke(BrushPaintMode::Smudge, 0.2, 40.0);
    const Trace high = RunStroke(BrushPaintMode::Smudge, 0.9, 40.0);
    Dump("pers=0.2", low);
    Dump("pers=0.9", high);
    assert(high.DragFront() > low.DragFront());
}

static void TestBlurIsNotRegressed() {
    std::cout << "[Teste 5] Blur continua so suavizando a borda..." << std::endl;
    const Trace blur = RunStroke(BrushPaintMode::Blur, 0.5, 40.0);
    Dump("Blur", blur);
    assert(blur.At(190).r == 220);       // intacto
    assert(blur.At(210).r < 40);         // nao arrasta vermelho
    assert(blur.At(220).r < 40);
}

// A camada some, é escondida ou travada no meio do traço (na sala, por outra pessoa): o dedo para de
// pintar e o traço fecha.
void TestLayerGoesAwayMidStroke() {
    enum class Loss { Hidden, Locked, Removed };
    for (const Loss loss : {Loss::Hidden, Loss::Locked, Loss::Removed}) {
        Canvas canvas(400, 200, 300.0);
        Setup(canvas, false);
        Layer& layer = *canvas.ActiveLayer();
        canvas.AddLayer("Outra");
        BrushEngine engine;
        BrushParams params{};
        params.mode = BrushPaintMode::Smudge;
        params.size = 40.0;
        engine.SetParams(params);
        engine.SetTargetLayerId(layer.Id());
        engine.BeginStroke(canvas, P(150, 100, 0));
        engine.UpdateStroke(canvas, P(180, 100, 8));
        const Color32 before = layer.Grid().GetPixel(260, 100);
        switch (loss) {
            case Loss::Hidden: layer.SetVisible(false); break;
            case Loss::Locked: layer.SetLocked(true); break;
            case Loss::Removed: assert(IsOk(canvas.RemoveLayer(0))); break;
        }
        engine.UpdateStroke(canvas, P(300, 100, 16));
        engine.EndStroke(canvas);
        if (loss != Loss::Removed) {
            assert(layer.Grid().GetPixel(260, 100) == before);
        }
    }
}

int main(int, char**) {
    std::cout << "Borda nitida em x=200: vermelho(220,20,20) | azul(20,20,220) ou vazio. Traco 150->300, y=100.\n";
    TestDirectionAndProgressiveMix();
    TestFadeIntoTransparent();
    TestScaleMonotonicity();
    TestPersistenceControlsReach();
    TestBlurIsNotRegressed();
    TestNoBandingOnLargeBrush();
    TestLayerGoesAwayMidStroke();
    std::cout << "SmudgeDirection: todos os testes passaram." << std::endl;
    return 0;
}
