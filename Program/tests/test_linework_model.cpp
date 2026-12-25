#include "../src/core/layers/layer.hpp"
#include "../src/core/linework/linework_model.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/core/linework/linework_spline.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <random>

using namespace Draw;

namespace {

ControlNode Node(double x, double y, float pressure = kLineworkDefaultPressure, float weight = 4,
                 Color32 color = Color32::Black()) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.pressure = pressure;
    n.weight = weight;
    n.color = color;
    return n;
}

LineworkStroke Stroke(std::vector<ControlNode> nodes, bool closed = false) {
    LineworkStroke s;
    s.nodes = std::move(nodes);
    s.is_closed = closed;
    return s;
}

Color32 PixelAt(const SparseGrid& grid, int32_t x, int32_t y) {
    return grid.GetPixel(x, y);
}

// Igualdade byte a byte de dois grids (mesmos ladrilhos, mesmos pixels).
bool SameGrid(const SparseGrid& a, const SparseGrid& b) {
    if (a.ActiveTileCount() != b.ActiveTileCount()) {
        return false;
    }
    for (const auto& [key, tile] : a.Tiles()) {
        const Tile* other = b.GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        if (!other || std::memcmp(tile->Data(), other->Data(), Tile::BYTE_SIZE) != 0) {
            return false;
        }
    }
    return true;
}

} // namespace

static void TestIdsAreMonotonic() {
    std::cout << "[Test 1] Ids monotônicos e nunca reusados..." << std::endl;
    LineworkModel model;
    const auto a = model.AddStroke(Stroke({Node(10, 10), Node(50, 10)}));
    const auto b = model.AddStroke(Stroke({Node(10, 30), Node(50, 30)}));
    assert(a != kInvalidStrokeId && b > a);
    assert(model.RemoveStroke(b).has_value());
    const auto c = model.AddStroke(Stroke({Node(10, 50), Node(50, 50)}));
    assert(c > b);
    assert(!model.RemoveStroke(b).has_value());
    assert(model.FindStroke(a) != nullptr && model.FindStroke(b) == nullptr);
    assert(model.Strokes().size() == 2);
}

static void TestSplinePassesThroughNodes() {
    std::cout << "[Test 2] Curva passa exatamente pelos nós..." << std::endl;
    const LineworkStroke s = Stroke({Node(0, 0), Node(40, 25), Node(80, -10), Node(120, 30)});
    const auto samples = SampleStroke(s);
    for (const ControlNode& n : s.nodes) {
        bool found = false;
        for (const auto& smp : samples) {
            if (smp.position.x == n.position.x && smp.position.y == n.position.y) {
                found = true;
                break;
            }
        }
        assert(found);
    }
    for (size_t i = 1; i < samples.size(); ++i) {
        assert((samples[i].position - samples[i - 1].position).Length() < 2 * kLineworkSampleSpacingPx);
    }

    const LineworkStroke closed = Stroke({Node(0, 0), Node(40, 0), Node(20, 30)}, true);
    const auto ring = SampleStroke(closed);
    assert(ring.front().position.x == ring.back().position.x);
    assert(ring.front().position.y == ring.back().position.y);

    assert(SampleStroke(Stroke({})).empty());
    assert(SampleStroke(Stroke({Node(5, 5)})).size() == 1);
}

static void TestCoverageAndColor() {
    std::cout << "[Test 3] Cobertura, espessura e cor..." << std::endl;
    LineworkModel model;
    const Color32 red(200, 20, 20, 255);
    model.AddStroke(Stroke({Node(50, 100, 1, 6, red), Node(150, 100, 1, 6, red)}));
    SparseGrid grid;
    RasterizeAllLinework(model, grid);

    const Color32 center = PixelAt(grid, 100, 100);
    assert(center.a == 255 && center.r == red.r && center.g == red.g && center.b == red.b);
    // Espessura 6 centrada em y = 100 cobre exatamente as linhas de pixel 97..102
    assert(PixelAt(grid, 100, 97).a == 255);
    assert(PixelAt(grid, 100, 102).a == 255);
    assert(PixelAt(grid, 100, 96).a == 0);
    assert(PixelAt(grid, 100, 103).a == 0);
    assert(PixelAt(grid, 100, 90).a == 0);
    assert(PixelAt(grid, 30, 100).a == 0);
}

static void TestPressureTapers() {
    std::cout << "[Test 4] Pressão afina o traço..." << std::endl;
    LineworkModel model;
    model.AddStroke(Stroke({Node(20, 50, 2, 6), Node(220, 50, 0, 6)}));
    SparseGrid grid;
    RasterizeAllLinework(model, grid);
    // Perto do começo (pressão alta) a linha é larga; perto do fim, fina ou transparente
    assert(PixelAt(grid, 40, 50 + 5).a > 0);
    assert(PixelAt(grid, 210, 50 + 5).a == 0);
    assert(PixelAt(grid, 219, 50).a < PixelAt(grid, 40, 50).a);
}

static void TestOnlyTouchedTilesExist() {
    std::cout << "[Test 5] Só ladrilhos tocados são alocados..." << std::endl;
    LineworkModel model;
    model.AddStroke(Stroke({Node(20, 20), Node(100, 60)}));
    SparseGrid grid;
    RasterizeAllLinework(model, grid);
    assert(grid.ActiveTileCount() == 1);

    model.AddStroke(Stroke({Node(240, 20), Node(270, 20)}));
    RasterizeAllLinework(model, grid);
    assert(grid.ActiveTileCount() == 2);
}

static void TestDeterministic() {
    std::cout << "[Test 6] Rasterização determinística byte a byte..." << std::endl;
    LineworkModel model;
    model.AddStroke(Stroke({Node(10, 10, 1, 8, Color32(10, 200, 30)), Node(300, 140, 2, 3), Node(520, 60, 0)}));
    model.AddStroke(Stroke({Node(100, 300), Node(140, 200), Node(260, 280)}, true));
    SparseGrid first;
    SparseGrid second;
    RasterizeAllLinework(model, first);
    for (int i = 0; i < 5; ++i) {
        RasterizeAllLinework(model, second);
        assert(SameGrid(first, second));
    }
}

// Linhas grossas, sobrepostas, coloridas e com pressão variando, em vários ladrilhos: o hash saiu do
// rasterizador de antes das threads e do atalho do pixel já coberto (2026-12-23).
static void TestThickLinesGolden() {
    std::cout << "[Test 6b] Linha grossa em varios ladrilhos: pixels fixados por hash..." << std::endl;
    constexpr uint64_t kExpected = 0xda718572024b67c9ull;
    LineworkModel model;
    for (int s = 0; s < 6; ++s) {
        std::vector<ControlNode> nodes;
        for (int n = 0; n < 5; ++n) {
            nodes.push_back(Node(40 + n * 170, 60 + s * 110 + ((n + s) % 2) * 90, 0.02f + 0.23f * float((n + s) % 5),
                                 float(3 + s * 14), Color32(uint8_t(n * 60), uint8_t(s * 40), 200, uint8_t(255 - s * 30))));
        }
        model.AddStroke(Stroke(std::move(nodes), s == 3));
    }
    SparseGrid grid;
    RasterizeAllLinework(model, grid);
    std::map<uint64_t, const Tile*> ordered;
    for (const auto& [key, tile] : grid.Tiles()) {
        ordered.emplace(key, tile.get());
    }
    assert(ordered.size() > 8);
    uint64_t hash = 1469598103934665603ull;
    const auto mix = [&hash](uint64_t v) { hash = (hash ^ v) * 1099511628211ull; };
    for (const auto& [key, tile] : ordered) {
        mix(key);
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            const Color32 c = tile->Data()[i];
            mix((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a);
        }
    }
    if (hash != kExpected) {
        std::cout << "  hash obtido: " << std::hex << hash << std::endl;
    }
    assert(hash == kExpected);
}

static void TestIncrementalMatchesFull() {
    std::cout << "[Test 7] Re-rasterizar só a área suja == rasterizar tudo..." << std::endl;
    LineworkModel model;
    const auto a = model.AddStroke(Stroke({Node(30, 30), Node(500, 40)}));
    model.AddStroke(Stroke({Node(240, 10, 1, 10), Node(260, 400, 1, 10)}));   // cruza ladrilhos
    const auto c = model.AddStroke(Stroke({Node(400, 300), Node(600, 500)}));

    SparseGrid incremental;
    RasterizeAllLinework(model, incremental);

    // Edita: move o traço A (cruza o B) e remove o C
    const auto dirty_a = model.ReplaceStroke(a, Stroke({Node(30, 200), Node(500, 220)}));
    assert(dirty_a.has_value());
    RasterizeLinework(model, incremental, *dirty_a);
    const auto dirty_c = model.RemoveStroke(c);
    assert(dirty_c.has_value());
    RasterizeLinework(model, incremental, *dirty_c);

    SparseGrid full;
    RasterizeAllLinework(model, full);
    assert(SameGrid(incremental, full));
}

// Aplica uma edicao e prova que re-rasterizar APENAS o dirty devolvido por ReplaceStroke
// produz exatamente o mesmo grid que rasterizar o modelo inteiro do zero.
static void CheckIncrementalEqualsFull(LineworkStroke initial, LineworkStroke edited, bool expect_surgical) {
    LineworkModel model;
    const auto id = model.AddStroke(std::move(initial));
    // Traço de fundo que cruza a área: ao limpar um ladrilho, todos os traços que o tocam
    // precisam ser repintados. Detecta dirty pequeno demais.
    model.AddStroke(Stroke({Node(0, 150), Node(600, 160), Node(300, 300)}));
    SparseGrid incremental;
    RasterizeAllLinework(model, incremental);

    const RectI before = model.FindStroke(id)->bounds;
    const auto dirty = model.ReplaceStroke(id, std::move(edited));
    assert(dirty.has_value());
    const RectI after = model.FindStroke(id)->bounds;

    if (expect_surgical) {
        const RectI wide = UnionRect(before, after);
        const int64_t surgical_area = static_cast<int64_t>(dirty->Width()) * dirty->Height();
        const int64_t wide_area = static_cast<int64_t>(wide.Width()) * wide.Height();
        assert(surgical_area < wide_area);
    }
    RasterizeLinework(model, incremental, *dirty);
    SparseGrid full;
    RasterizeAllLinework(model, full);
    assert(SameGrid(incremental, full));
}

static void TestSurgicalDirtyMatchesFull() {
    std::cout << "[Test 8] Dirty cirúrgico (1 nó) == rasterizar tudo, em vários modos..." << std::endl;
    const std::vector<ControlNode> base = {
        Node(30, 40), Node(120, 90), Node(210, 50), Node(300, 130),
        Node(390, 60), Node(480, 150), Node(560, 80), Node(600, 200)};

    {   // mover um nó do meio (Catmull-Rom influencia 4 segmentos)
        auto edited = Stroke(base);
        edited.nodes[3].position = Vec2(300, 260);
        CheckIncrementalEqualsFull(Stroke(base), std::move(edited), true);
    }
    {   // só pressão
        auto edited = Stroke(base);
        edited.nodes[5].pressure = 0.1f;
        CheckIncrementalEqualsFull(Stroke(base), std::move(edited), true);
    }
    {   // só cor
        auto edited = Stroke(base);
        edited.nodes[2].color = Color32(250, 40, 40);
        CheckIncrementalEqualsFull(Stroke(base), std::move(edited), true);
    }
    {   // curva fechada: o wrap faz 5 dos 8 segmentos serem influenciados, entao o dirty cobre
        // os bounds todos (superconjunto seguro). O que importa aqui e a equivalencia do grid.
        auto initial = Stroke(base, true);
        auto edited = Stroke(base, true);
        edited.nodes[0].position = Vec2(10, 10);
        CheckIncrementalEqualsFull(std::move(initial), std::move(edited), false);
    }
    {   // Linear: influência só nos 2 segmentos adjacentes
        auto initial = Stroke(base);
        initial.interpolation = LineworkInterpolation::Linear;
        auto edited = Stroke(base);
        edited.interpolation = LineworkInterpolation::Linear;
        edited.nodes[4].position = Vec2(390, 300);
        CheckIncrementalEqualsFull(std::move(initial), std::move(edited), true);
    }
    {   // so a interpolacao muda (nos identicos): SameShapeStructure precisa detectar, senao o
        // dirty ficaria vazio e a rasterizacao seria pulada deixando pixels da curva antiga
        auto initial = Stroke(base);
        auto edited = Stroke(base);
        edited.interpolation = LineworkInterpolation::Linear;
        CheckIncrementalEqualsFull(std::move(initial), std::move(edited), false);
    }
    {   // estrutura muda: fallback para os bounds completos
        auto edited = Stroke(base);
        edited.nodes.insert(edited.nodes.begin() + 3, Node(255, 300));
        CheckIncrementalEqualsFull(Stroke(base), std::move(edited), false);
        auto shorter = Stroke(base);
        shorter.nodes.pop_back();
        CheckIncrementalEqualsFull(Stroke(base), std::move(shorter), false);
    }
}

static void TestRemovingEverythingFreesTiles() {
    std::cout << "[Test 9] Remover todos os traços libera os ladrilhos (I4)..." << std::endl;
    LineworkModel model;
    const auto a = model.AddStroke(Stroke({Node(10, 10), Node(600, 600)}));
    SparseGrid grid;
    RasterizeAllLinework(model, grid);
    assert(grid.ActiveTileCount() > 0);
    const auto dirty = model.RemoveStroke(a);
    RasterizeLinework(model, grid, *dirty);
    assert(grid.ActiveTileCount() == 0);
}

static void TestLayerOwnsModel() {
    std::cout << "[Test 10] Camada Linework possui modelo; Clone copia fundo..." << std::endl;
    Layer raster("R", LayerType::Raster);
    assert(raster.Linework() == nullptr);

    Layer vector_layer("V", LayerType::VectorLinework);
    assert(vector_layer.Linework() != nullptr);
    vector_layer.Linework()->AddStroke(Stroke({Node(0, 0), Node(10, 10)}));

    auto clone = vector_layer.Clone();
    assert(clone->Linework() != nullptr);
    assert(clone->Linework()->Strokes().size() == 1);
    clone->Linework()->AddStroke(Stroke({Node(5, 5), Node(20, 5)}));
    assert(vector_layer.Linework()->Strokes().size() == 1);
}

static void TestRejectsInvalidInput() {
    std::cout << "[Test 11] Entrada inválida é recusada sem alterar o modelo..." << std::endl;
    LineworkModel model;
    const auto ok = model.AddStroke(Stroke({Node(0, 0), Node(10, 10)}));
    assert(ok != kInvalidStrokeId);

    const double nan = std::numeric_limits<double>::quiet_NaN();
    assert(model.AddStroke(Stroke({Node(nan, 0), Node(10, 10)})) == kInvalidStrokeId);
    assert(model.AddStroke(Stroke({Node(0, 0), Node(kLineworkMaxAbsCoordinatePx * 2, 0)})) == kInvalidStrokeId);
    assert(model.AddStroke(Stroke({Node(0, 0, 1, -1), Node(10, 0)})) == kInvalidStrokeId);
    assert(!model.ReplaceStroke(ok, Stroke({Node(0, nan)})).has_value());
    assert(model.Strokes().size() == 1);
    assert(model.FindStroke(ok)->nodes[1].position.x == 10);

    // Corda enorme (mas válida) não explode: amostras limitadas por segmento
    const auto far = model.AddStroke(Stroke({Node(0, 0), Node(kLineworkMaxAbsCoordinatePx, 0)}));
    assert(far != kInvalidStrokeId);
    assert(SampleStroke(*model.FindStroke(far)).size() <= (1u << 16) + 2);
}

// Os limites saem dos extremos da curva, e a rasterização pula o que está longe: os dois têm de dar o
// mesmo que calcular todas as amostras.
static void TestShortcutsMatchEverySample() {
    std::cout << "[Test 11b] Limites e trechos perto da área batem com o traço amostrado por inteiro..." << std::endl;
    std::mt19937 random(20261225);
    for (int round = 0; round < 400; ++round) {
        std::uniform_real_distribution<double> place(-900, 1700);
        std::uniform_real_distribution<float> pressure(0, 2);
        std::vector<ControlNode> nodes;
        const int count = 1 + round % 7;
        for (int i = 0; i < count; ++i) {
            const bool repeated = i > 0 && round % 11 == 0;
            nodes.push_back(repeated ? nodes.back()
                                     : Node(place(random), place(random), pressure(random), 1.0f + round % 60,
                                            Color32(static_cast<uint8_t>(random() % 256), 90, 30, 200)));
        }
        LineworkStroke stroke = Stroke(std::move(nodes), round % 3 == 0);
        stroke.interpolation = round % 2 ? LineworkInterpolation::Linear : LineworkInterpolation::Smooth;

        const auto samples = SampleStroke(stroke);
        const RectI bounds = ComputeStrokeBounds(stroke);
        double min_x = samples[0].position.x, max_x = min_x, min_y = samples[0].position.y, max_y = min_y;
        float radius = 0;
        for (const LineworkSample& s : samples) {
            min_x = std::min(min_x, s.position.x);
            max_x = std::max(max_x, s.position.x);
            min_y = std::min(min_y, s.position.y);
            max_y = std::max(max_y, s.position.y);
            radius = std::max(radius, s.radius);
        }
        const double pad = std::ceil(radius) + 1;
        assert(bounds.x0 == std::floor(min_x - pad) && bounds.x1 == std::ceil(max_x + pad) + 1);
        assert(bounds.y0 == std::floor(min_y - pad) && bounds.y1 == std::ceil(max_y + pad) + 1);

        // Só um ladrilho, contra o mesmo ladrilho do traço pintado inteiro.
        LineworkModel model;
        assert(model.AddStroke(stroke) != kInvalidStrokeId);
        SparseGrid whole;
        RasterizeAllLinework(model, whole);
        const int32_t tx = static_cast<int32_t>(random() % 5) - 1;
        const int32_t ty = static_cast<int32_t>(random() % 5) - 1;
        SparseGrid part;
        RasterizeLinework(model, part, RectI(tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE));
        const Tile* a = whole.GetTile(tx, ty);
        const Tile* b = part.GetTile(tx, ty);
        assert((a == nullptr) == (b == nullptr));
        assert(!a || std::memcmp(a->Data(), b->Data(), Tile::BYTE_SIZE) == 0);
    }
}

// Reta com as pontas a milhões de pixels (amostras bem espaçadas): na folha, a mesma reta curta.
static void TestFarLineMatchesNearLine() {
    std::cout << "[Test 11c] A reta de pontas muito longe pinta a folha como a reta curta..." << std::endl;
    constexpr double kFar = 1 << 23;
    constexpr double kNear = 3000;
    constexpr int kRoundingLevels = 2;
    const RectI page(0, 0, 4 * Tile::SIZE, 4 * Tile::SIZE);
    for (int step = 0; step < 24; ++step) {
        const double angle = step * 0.2618;   // passa pela horizontal, pela vertical e pelas diagonais
        const Vec2 way(std::cos(angle), std::sin(angle));
        const Vec2 center(400 + step, 520 - step);
        SparseGrid grids[2];
        for (int far = 0; far < 2; ++far) {
            const double reach = far ? kFar : kNear;
            LineworkStroke line = Stroke({Node(center.x - way.x * reach, center.y - way.y * reach, 1, 1.0f + step * 3),
                                          Node(center.x + way.x * reach, center.y + way.y * reach, 1, 1.0f + step * 3)});
            line.interpolation = LineworkInterpolation::Linear;
            LineworkModel model;
            assert(model.AddStroke(std::move(line)) != kInvalidStrokeId);
            RasterizeLinework(model, grids[far], page);
        }
        for (int32_t y = page.y0; y < page.y1; ++y) {
            for (int32_t x = page.x0; x < page.x1; ++x) {
                assert(std::abs(int(PixelAt(grids[0], x, y).a) - int(PixelAt(grids[1], x, y).a)) <= kRoundingLevels);
            }
        }
    }
}

static void TestBytesCountsReservedCapacity() {
    std::cout << "[Test 12] Bytes() conta capacity(), nao so size() (orcamento I3)..." << std::endl;
    LineworkStroke reserved;
    reserved.nodes.reserve(1000);
    reserved.nodes.push_back(Node(0, 0));
    reserved.nodes.push_back(Node(20, 20));
    LineworkModel with_reserve;
    assert(with_reserve.AddStroke(std::move(reserved)) != kInvalidStrokeId);

    LineworkStroke tight;
    tight.nodes.push_back(Node(0, 0));
    tight.nodes.push_back(Node(20, 20));
    LineworkModel without_reserve;
    assert(without_reserve.AddStroke(std::move(tight)) != kInvalidStrokeId);

    assert(with_reserve.Bytes() > without_reserve.Bytes());
    assert(with_reserve.Bytes() >= 1000 * sizeof(ControlNode));
}

int main(int, char**) {
    TestIdsAreMonotonic();
    TestSplinePassesThroughNodes();
    TestCoverageAndColor();
    TestPressureTapers();
    TestOnlyTouchedTilesExist();
    TestDeterministic();
    TestThickLinesGolden();
    TestIncrementalMatchesFull();
    TestSurgicalDirtyMatchesFull();
    TestRemovingEverythingFreesTiles();
    TestLayerOwnsModel();
    TestRejectsInvalidInput();
    TestShortcutsMatchEverySample();
    TestFarLineMatchesNearLine();
    TestBytesCountsReservedCapacity();
    std::cout << "LineworkModel: todos os testes passaram." << std::endl;
    return 0;
}
