#include "../src/core/linework/linework_editing.hpp"
#include "../src/core/linework/linework_spline.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

ControlNode Node(double x, double y, float weight = 4) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.weight = weight;
    return n;
}

LineworkStroke Stroke(std::vector<ControlNode> nodes,
                      LineworkInterpolation interpolation = LineworkInterpolation::Smooth) {
    LineworkStroke s;
    s.nodes = std::move(nodes);
    s.interpolation = interpolation;
    return s;
}

} // namespace

static void TestRdpKeepsCornersDropsNoise() {
    std::cout << "[Test 1] RDP mantém pontas e cantos, descarta pontos colineares..." << std::endl;
    std::vector<FreehandPoint> pts;
    for (int x = 0; x <= 100; ++x) {
        pts.push_back({Vec2(x, 0), 1});            // reta horizontal
    }
    for (int y = 1; y <= 100; ++y) {
        pts.push_back({Vec2(100, y), 1});          // canto em (100,0) e reta vertical
    }
    const Color32 blue(10, 20, 200);
    const auto nodes = BuildNodesFromFreehand(pts, 5, blue, 1);
    assert(nodes.size() == 3);
    assert(nodes[0].position.x == 0 && nodes[0].position.y == 0);
    assert(nodes[1].position.x == 100 && nodes[1].position.y == 0);
    assert(nodes[2].position.x == 100 && nodes[2].position.y == 100);
    assert(nodes[1].weight == 5 && nodes[1].color == blue);

    assert(BuildNodesFromFreehand({}, 5, blue, 1).empty());
    assert(BuildNodesFromFreehand({{Vec2(3, 4), 1}}, 5, blue, 1).size() == 1);
}

static void TestRdpKeepsPressureAndClamps() {
    std::cout << "[Test 2] Nós herdam a pressão do ponto (limitada a [0, 2])..." << std::endl;
    const std::vector<FreehandPoint> pts = {{Vec2(0, 0), 0.25f}, {Vec2(50, 40), 9}, {Vec2(100, 0), -1}};
    const auto nodes = BuildNodesFromFreehand(pts, 4, Color32::Black(), 1);
    assert(nodes.size() == 3);
    assert(nodes[0].pressure == 0.25f);
    assert(nodes[1].pressure == kLineworkMaxPressure);
    assert(nodes[2].pressure == kLineworkMinPressure);
}

static void TestFindNearestNodePrefersTopStroke() {
    std::cout << "[Test 3] Nó mais próximo; empate fica com o traço de cima..." << std::endl;
    LineworkModel model;
    const auto bottom = model.AddStroke(Stroke({Node(10, 10), Node(100, 10)}));
    const auto top = model.AddStroke(Stroke({Node(10, 10), Node(10, 100)}));
    const auto hit = FindNearestNode(model, Vec2(11, 11), 5);
    assert(hit && hit->stroke == top && hit->node == 0);
    const auto far_hit = FindNearestNode(model, Vec2(99, 12), 5);
    assert(far_hit && far_hit->stroke == bottom && far_hit->node == 1);
    assert(!FindNearestNode(model, Vec2(50, 50), 5));
}

static void TestFindStrokeAtUsesThickness() {
    std::cout << "[Test 4] Traço sob o cursor considera a espessura..." << std::endl;
    LineworkModel model;
    const auto thick = model.AddStroke(Stroke({Node(0, 100, 20), Node(200, 100, 20)}));
    assert(FindStrokeAt(model, Vec2(100, 108), 1) == thick);    // dentro da meia espessura (10)
    assert(!FindStrokeAt(model, Vec2(100, 125), 1).has_value());
    const auto thin = model.AddStroke(Stroke({Node(100, 0, 2), Node(100, 200, 2)}));
    assert(FindStrokeAt(model, Vec2(100, 100), 1) == thin);     // cruzamento: o de cima
}

static void TestLinearInterpolationIsStraight() {
    std::cout << "[Test 5] Interpolação Linear não arredonda os cantos..." << std::endl;
    const auto line = SampleStroke(Stroke({Node(0, 0), Node(100, 0), Node(100, 100)}, LineworkInterpolation::Linear));
    for (const auto& s : line) {
        const bool on_first_leg = std::abs(s.position.y) < 1e-9 && s.position.x <= 100;
        const bool on_second_leg = std::abs(s.position.x - 100) < 1e-9;
        assert(on_first_leg || on_second_leg);
    }
    // A mesma geometria em Smooth sai do eixo perto do canto (prova de que o modo faz diferença)
    const auto smooth = SampleStroke(Stroke({Node(0, 0), Node(100, 0), Node(100, 100)}));
    bool left_axis = false;
    for (const auto& s : smooth) {
        if (std::abs(s.position.y) > 1 && std::abs(s.position.x - 100) > 1) {
            left_axis = true;
        }
    }
    assert(left_axis);
}

static LineworkStroke LineOf(int nodes) {
    LineworkStroke stroke;
    for (int i = 0; i < nodes; ++i) {
        ControlNode node;
        node.position = Vec2(20.0 + 40.0 * i, 50);
        stroke.nodes.push_back(node);
    }
    return stroke;
}

static void TestEraseSegment() {
    std::cout << "[Trecho] achar e apagar o trecho entre dois nós..." << std::endl;
    LineworkModel model;
    const LineworkStrokeId id = model.AddStroke(LineOf(5));   // nós em x = 20, 60, 100, 140, 180
    const auto hit = FindSegmentAt(model, Vec2(118, 52), 6);
    assert(hit && hit->stroke == id && hit->segment == 2);
    assert(FindStrokeAt(model, Vec2(118, 52), 6) == id);
    assert(!FindSegmentAt(model, Vec2(118, 70), 6));
    const LineworkStroke& line = *model.FindStroke(id);

    const auto middle = EraseSegment(line, 1);
    assert(middle.size() == 2 && middle[0].nodes.size() == 2 && middle[1].nodes.size() == 3);
    assert(middle[0].nodes.back().position.x == 60 && middle[1].nodes.front().position.x == 100);
    const auto tip = EraseSegment(line, 0);   // o nó que sobra sozinho some
    assert(tip.size() == 1 && tip[0].nodes.size() == 4);
    assert(EraseSegment(LineOf(2), 0).empty());
    assert(EraseSegment(line, 4).empty());

    LineworkStroke ring = LineOf(4);
    ring.is_closed = true;
    const auto opened = EraseSegment(ring, 1);
    assert(opened.size() == 1 && !opened[0].is_closed && opened[0].nodes.size() == 4);
    assert(opened[0].nodes.front().position.x == 100 && opened[0].nodes.back().position.x == 60);
    const auto seam = EraseSegment(ring, 3);   // o trecho que fecha
    assert(seam.size() == 1 && seam[0].nodes.front().position.x == 20 && seam[0].nodes.back().position.x == 140);
}

int main(int, char**) {
    TestEraseSegment();
    TestRdpKeepsCornersDropsNoise();
    TestRdpKeepsPressureAndClamps();
    TestFindNearestNodePrefersTopStroke();
    TestFindStrokeAtUsesThickness();
    TestLinearInterpolationIsStraight();
    std::cout << "LineworkEditing: todos os testes passaram." << std::endl;
    return 0;
}
