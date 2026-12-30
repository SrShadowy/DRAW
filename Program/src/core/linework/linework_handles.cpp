#include "linework_handles.hpp"
#include "linework_spline.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Derivada na ponta de uma cúbica = 3 × (ponto de controle − ponta).
constexpr double kTangentPerHandle = 3;
// Os dois lados contam como a mesma direção até cerca de 1° de diferença: seno de 1/50.
constexpr double kSmoothSineDivisor = 50;

Vec2 TangentFor(Vec2 handle_offset) {
    const Vec2 tangent = handle_offset * kTangentPerHandle;
    return Vec2(std::clamp(tangent.x, -kLineworkMaxAbsTangentPx, kLineworkMaxAbsTangentPx),
                std::clamp(tangent.y, -kLineworkMaxAbsTangentPx, kLineworkMaxAbsTangentPx));
}

struct Neighbors {
    std::optional<size_t> segment_in;    // o segmento que chega no nó
    std::optional<size_t> segment_out;   // o que sai dele
};

Neighbors NeighborsOf(const LineworkStroke& stroke, size_t node) {
    Neighbors out;
    const size_t segments = SegmentCount(stroke);
    const size_t count = stroke.nodes.size();
    if (segments == 0 || node >= count) {
        return out;
    }
    const bool closed = segments == count;
    if (node > 0 || closed) {
        out.segment_in = (node + count - 1) % count;
    }
    if (node < segments) {
        out.segment_out = node;
    }
    return out;
}

} // namespace

NodeHandles HandlesOf(const LineworkStroke& stroke, size_t node) {
    NodeHandles handles;
    if (stroke.interpolation == LineworkInterpolation::Linear) {
        return handles;
    }
    const Neighbors around = NeighborsOf(stroke, node);
    if (around.segment_in) {
        handles.in = stroke.nodes[node].position - TangentAt(stroke, *around.segment_in, 1) / kTangentPerHandle;
    }
    if (around.segment_out) {
        handles.out = stroke.nodes[node].position + TangentAt(stroke, *around.segment_out, 0) / kTangentPerHandle;
    }
    return handles;
}

void MoveHandle(LineworkStroke& stroke, size_t node, LineworkSide side, Vec2 position, bool keep_smooth) {
    const NodeHandles before = HandlesOf(stroke, node);
    if (!(side == LineworkSide::In ? before.in : before.out)) {
        return;
    }
    ControlNode& target = stroke.nodes[node];
    const Vec2 offset = position - target.position;
    // As duas direções apontam para a frente do traço: a alça de chegada fica atrás do nó.
    const Vec2 tangent = TangentFor(side == LineworkSide::In ? offset * -1 : offset);
    (side == LineworkSide::In ? target.tangent_in : target.tangent_out) = tangent;
    const std::optional<Vec2>& other = side == LineworkSide::In ? before.out : before.in;
    const double length = tangent.Length();
    if (!keep_smooth || !other || length <= 0) {
        return;
    }
    const double other_length = (*other - target.position).Length();
    (side == LineworkSide::In ? target.tangent_out : target.tangent_in) = TangentFor(tangent * (other_length / length));
}

void PullHandles(ControlNode& node, Vec2 out) {
    node.tangent_in = TangentFor(out - node.position);
    node.tangent_out = node.tangent_in;
}

bool IsSmoothNode(const LineworkStroke& stroke, size_t node) {
    const NodeHandles handles = HandlesOf(stroke, node);
    if (!handles.in || !handles.out) {
        return true;
    }
    const Vec2 in = stroke.nodes[node].position - *handles.in;
    const Vec2 out = *handles.out - stroke.nodes[node].position;
    const double scale = in.Length() * out.Length();
    const double dot = in.x * out.x + in.y * out.y;
    const double cross = in.x * out.y - in.y * out.x;
    return scale <= 0 || (dot > 0 && std::abs(cross) * kSmoothSineDivisor <= scale);
}

void MakeCorner(LineworkStroke& stroke, size_t node) {
    const Neighbors around = NeighborsOf(stroke, node);
    if (!around.segment_in || !around.segment_out) {
        return;
    }
    ControlNode& target = stroke.nodes[node];
    target.tangent_in = target.position - stroke.nodes[*around.segment_in].position;
    target.tangent_out = stroke.nodes[(node + 1) % stroke.nodes.size()].position - target.position;
}

void MakeAutomatic(ControlNode& node) noexcept {
    node.tangent_in.reset();
    node.tangent_out.reset();
}

} // namespace Draw
