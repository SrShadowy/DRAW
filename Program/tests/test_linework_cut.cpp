// Corte em qualquer ponto, borracha "só onde passar" e nó no meio da linha: a forma do traço não muda.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/linework/linework_cut.hpp"
#include "../src/core/linework/linework_editing.hpp"
#include "../src/core/linework/linework_handles.hpp"
#include "../src/core/linework/linework_spline.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

using namespace Draw;

namespace {

constexpr double kSamePx = 1e-6;

LineworkStroke RandomStroke(std::mt19937& random, bool closed, LineworkInterpolation interpolation) {
    std::uniform_real_distribution<double> unit(0, 1);
    LineworkStroke stroke;
    stroke.is_closed = closed;
    stroke.interpolation = interpolation;
    for (int i = 0; i < 6; ++i) {
        ControlNode node;
        node.position = Vec2(100.0 * i + 60 * unit(random), 400 * unit(random));
        node.weight = static_cast<float>(2 + 10 * unit(random));
        node.pressure = static_cast<float>(0.3 + unit(random));
        node.color = Color32(static_cast<uint8_t>(200 * unit(random)), 40, 90);
        stroke.nodes.push_back(node);
    }
    stroke.bounds = ComputeStrokeBounds(stroke);
    return stroke;
}

// `piece` desenha o trecho [from, to] de `original`: mesma posição e mesma espessura, ponto a ponto.
void ExpectSameCurve(const LineworkStroke& original, const LineworkStroke& piece, double from, double to) {
    std::vector<double> params{from};
    for (double node = std::floor(from) + 1; node < to; ++node) {
        params.push_back(node);
    }
    params.push_back(to);
    assert(piece.nodes.size() == params.size() && SegmentCount(piece) == params.size() - 1);
    for (size_t i = 0; i + 1 < params.size(); ++i) {
        for (const double t : {0.0, 0.2, 0.5, 0.9}) {
            const LineworkSample expected = SampleAt(original, params[i] + (params[i + 1] - params[i]) * t);
            const LineworkSample got = SampleAt(piece, static_cast<double>(i) + t);
            assert((expected.position - got.position).Length() < kSamePx);
            assert(std::abs(expected.radius - got.radius) < 1e-3);
            assert(std::abs(expected.color.r - got.color.r) <= 1);
        }
    }
}

bool SameNodes(const LineworkStroke& a, const LineworkStroke& b) {
    return a.nodes.size() == b.nodes.size() && std::equal(a.nodes.begin(), a.nodes.end(), b.nodes.begin(), SameNode);
}

LineworkStroke Horizontal(double y, float weight) {
    LineworkStroke stroke;
    for (const double x : {20.0, 120.0, 220.0}) {
        ControlNode node;
        node.position = Vec2(x, y);
        node.weight = weight;
        stroke.nodes.push_back(node);
    }
    stroke.bounds = ComputeStrokeBounds(stroke);
    return stroke;
}

} // namespace

static void TestCutKeepsShape() {
    std::cout << "[1] Corte em qualquer ponto: os pedaços desenham a mesma curva, sem nós a mais..." << std::endl;
    std::mt19937 random(7);
    std::uniform_real_distribution<double> unit(0, 1);
    for (int i = 0; i < 200; ++i) {
        const bool closed = i % 2 == 1;
        const auto interpolation = i % 4 < 2 ? LineworkInterpolation::Smooth : LineworkInterpolation::Linear;
        const LineworkStroke stroke = RandomStroke(random, closed, interpolation);
        const double end = static_cast<double>(SegmentCount(stroke));
        const double from = 0.1 + (end - 1.2) * unit(random);
        const double to = from + unit(random);
        const auto pieces = RemainingPieces(stroke, {{from, to}});
        if (closed) {
            assert(pieces.size() == 1 && !pieces[0].is_closed);
            ExpectSameCurve(stroke, pieces[0], to, from + end);
        } else {
            assert(pieces.size() == 2);
            ExpectSameCurve(stroke, pieces[0], 0, from);
            ExpectSameCurve(stroke, pieces[1], to, end);
        }
        // Cortar o que já foi cortado também guarda a forma.
        const double again = static_cast<double>(SegmentCount(pieces[0])) * 0.4;
        const auto halves = RemainingPieces(pieces[0], {{again, again}});
        assert(halves.size() == 2);
        ExpectSameCurve(pieces[0], halves[0], 0, again);
        ExpectSameCurve(pieces[0], halves[1], again, static_cast<double>(SegmentCount(pieces[0])));
    }
}

static void TestInsertAndRemoveNode() {
    std::cout << "[2] Nó no meio da linha não muda a forma; tirá-lo devolve o traço de antes..." << std::endl;
    std::mt19937 random(11);
    std::uniform_real_distribution<double> unit(0, 1);
    for (int i = 0; i < 100; ++i) {
        const LineworkStroke stroke = RandomStroke(random, i % 2 == 1, LineworkInterpolation::Smooth);
        const double param = 0.05 + (static_cast<double>(SegmentCount(stroke)) - 0.1) * unit(random);
        if (param - std::floor(param) < 0.01) {
            continue;
        }
        const NodeInsertion added = InsertNodeAt(stroke, param);
        assert(added.stroke.nodes.size() == stroke.nodes.size() + 1 && added.stroke.is_closed == stroke.is_closed);
        const Vec2 at = added.stroke.nodes[added.node].position;
        assert((at - SampleAt(stroke, param).position).Length() < kSamePx);
        const double whole = std::floor(param);
        const Vec2 before = SampleAt(added.stroke, whole + 0.5).position;
        assert((before - SampleAt(stroke, whole + (param - whole) * 0.5).position).Length() < kSamePx);
        const Vec2 after = SampleAt(added.stroke, whole + 1.5).position;
        assert((after - SampleAt(stroke, param + (whole + 1 - param) * 0.5).position).Length() < kSamePx);
        assert(SameNodes(WithoutNode(added.stroke, added.node), stroke));
    }
    const LineworkStroke line = Horizontal(50, 4);
    assert(SameNodes(InsertNodeAt(line, 1).stroke, line) && InsertNodeAt(line, 1).node == 1);
}

static void TestEraserRanges() {
    std::cout << "[3] Borracha só onde passar: o vão tem o tamanho dela; varrida longa não deixa resto..." << std::endl;
    const LineworkStroke line = Horizontal(50, 6);
    const double radius = 10;
    const auto ranges = RangesUnderBrush(line, Vec2(170, 50), Vec2(170, 50), radius);
    assert(ranges.size() == 1);
    // A linha para meia espessura antes, para a ponta redonda não entrar no vão.
    assert(std::abs(SampleAt(line, ranges[0].from).position.x - (170 - radius - 3)) < 0.01);
    assert(std::abs(SampleAt(line, ranges[0].to).position.x - (170 + radius + 3)) < 0.01);
    assert(RangesUnderBrush(line, Vec2(170, 80), Vec2(170, 80), radius).empty());

    std::vector<CurveRange> merged;
    for (double x = 60; x < 180; x += 7) {
        MergeRanges(merged, RangesUnderBrush(line, Vec2(x, 50), Vec2(x + 7, 50), radius));
    }
    assert(merged.size() == 1);
    const auto pieces = RemainingPieces(line, merged);
    assert(pieces.size() == 2 && pieces[0].nodes.back().position.x < 50 && pieces[1].nodes.front().position.x > 190);
    assert(RemainingPieces(line, RangesUnderBrush(line, Vec2(0, 50), Vec2(240, 50), radius)).empty());
    LineworkStroke dot;
    dot.nodes.push_back(line.nodes[0]);
    dot.bounds = ComputeStrokeBounds(dot);
    const auto on_dot = RangesUnderBrush(dot, Vec2(22, 50), Vec2(22, 50), radius);
    assert(on_dot.size() == 1 && RemainingPieces(dot, on_dot).empty());
}

static void TestPaintOrderAndHistory() {
    std::cout << "[4] Traço novo numa altura escolhida da ordem de pintura; desfazer e refazer..." << std::endl;
    Canvas canvas(256, 256);
    HistoryManager history;
    Layer* layer = canvas.AddLayer("Linhas", LayerType::VectorLinework).get();
    LineworkModel& model = *layer->Linework();
    const auto low = model.AddStroke(Horizontal(50, 4));
    const auto high = model.AddStroke(Horizontal(90, 4));
    LineworkStrokeId middle = kInvalidStrokeId;
    {
        DocumentTransaction tx(canvas, history, "teste");
        middle = tx.AddLineworkStroke(layer->Id(), Horizontal(70, 4), nullptr, 1);
        tx.Commit();
    }
    const auto order_ok = [&] {
        return model.Strokes().size() == 3 && model.Strokes()[0].id == low && model.Strokes()[1].id == middle &&
               model.Strokes()[2].id == high;
    };
    assert(order_ok());
    assert(history.Undo(canvas));
    assert(model.Strokes().size() == 2);
    assert(history.Redo(canvas));
    assert(order_ok());
}

static void TestTangentsFollowTheDocument() {
    std::cout << "[5] As direções fixas acompanham giro e mudança de lugar; valor absurdo é recusado..." << std::endl;
    std::mt19937 random(3);
    LineworkModel model;
    const auto id = model.AddStroke(RemainingPieces(RandomStroke(random, false, LineworkInterpolation::Smooth), {{1.3, 1.7}})[1]);
    const LineworkStroke before = *model.FindStroke(id);
    assert(before.nodes[0].tangent_out);
    const auto turn = [](Vec2 p) { return Vec2(500 - p.y, p.x); };
    model.MapPositions(turn);
    const LineworkStroke& turned = *model.FindStroke(id);
    for (const double param : {0.3, 0.8, 1.4}) {
        assert((turned.nodes.size() == before.nodes.size()));
        assert((SampleAt(turned, param).position - turn(SampleAt(before, param).position)).Length() < kSamePx);
    }
    LineworkStroke broken = before;
    broken.nodes[0].tangent_out = Vec2(std::numeric_limits<double>::infinity(), 0);
    assert(!IsValidStroke(broken));
    broken.nodes[0].tangent_out = Vec2(kLineworkMaxAbsTangentPx * 2, 0);
    assert(!IsValidStroke(broken));
}

void TestHandles() {
    std::cout << "Alças: lado, quina, volta ao automático e amostras juntas em laço grande..." << std::endl;
    std::mt19937 random(11);
    for (const bool closed : {false, true}) {
        const LineworkStroke before = RandomStroke(random, closed, LineworkInterpolation::Smooth);
        const NodeHandles start = HandlesOf(before, 0);
        assert(start.out && start.in.has_value() == closed && IsSmoothNode(before, 2));
        LineworkStroke moved = before;
        const double kept = (*HandlesOf(before, 2).out - before.nodes[2].position).Length();
        MoveHandle(moved, 2, LineworkSide::In, before.nodes[2].position + Vec2(30, 40), /*keep_smooth=*/true);
        assert((*HandlesOf(moved, 2).in - before.nodes[2].position - Vec2(30, 40)).Length() < kSamePx);
        assert(std::abs((*HandlesOf(moved, 2).out - before.nodes[2].position).Length() - kept) < kSamePx);
        assert(IsSmoothNode(moved, 2));
        MakeCorner(moved, 2);
        assert(!IsSmoothNode(moved, 2));
        MakeAutomatic(moved.nodes[2]);
        assert(SameNodes(moved, before));
    }
    assert(!HandlesOf(RandomStroke(random, false, LineworkInterpolation::Linear), 2).out);

    // Nós quase juntos e alças longas: a curva anda muito mais que a corda, e as amostras seguem juntas.
    LineworkStroke loop;
    loop.nodes.resize(2);
    loop.nodes[1].position = Vec2(2, 0);
    MoveHandle(loop, 0, LineworkSide::Out, Vec2(-200, 300), false);
    MoveHandle(loop, 1, LineworkSide::In, Vec2(200, 300), false);
    const std::vector<LineworkSample> samples = SampleStroke(loop);
    for (size_t i = 1; i < samples.size(); ++i) {
        assert((samples[i].position - samples[i - 1].position).Length() < 3 * kLineworkSampleSpacingPx);
    }
}

int main(int, char**) {
    TestCutKeepsShape();
    TestInsertAndRemoveNode();
    TestEraserRanges();
    TestPaintOrderAndHistory();
    TestTangentsFollowTheDocument();
    TestHandles();
    std::cout << "LineworkCut: todos os testes passaram." << std::endl;
    return 0;
}
