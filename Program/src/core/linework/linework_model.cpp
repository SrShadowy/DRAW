#include "linework_model.hpp"
#include "linework_spline.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace Draw {

namespace {

constexpr size_t kNotFound = std::numeric_limits<size_t>::max();
// Catmull-Rom uniforme: um no aparece como n0/n1/n2/n3 nas formulas dos segmentos vizinhos,
// logo influencia 2 segmentos para cada lado. No modo Linear, so os 2 adjacentes.
constexpr long kSmoothInfluence = 2;
constexpr long kLinearInfluence = 1;

bool SameTangent(const std::optional<Vec2>& a, const std::optional<Vec2>& b) noexcept {
    return a.has_value() == b.has_value() && (!a || (a->x == b->x && a->y == b->y));
}

bool IsValidTangent(const std::optional<Vec2>& t) noexcept {
    return !t || (std::isfinite(t->x) && std::isfinite(t->y) && std::abs(t->x) <= kLineworkMaxAbsTangentPx &&
                  std::abs(t->y) <= kLineworkMaxAbsTangentPx);
}

Vec2 ClampToLimits(Vec2 p) noexcept {
    return Vec2(std::clamp(p.x, -kLineworkMaxAbsCoordinatePx, kLineworkMaxAbsCoordinatePx),
                std::clamp(p.y, -kLineworkMaxAbsCoordinatePx, kLineworkMaxAbsCoordinatePx));
}

bool SameShapeStructure(const LineworkStroke& a, const LineworkStroke& b) noexcept {
    return !a.nodes.empty() && a.nodes.size() == b.nodes.size() &&
           a.is_closed == b.is_closed && a.interpolation == b.interpolation;
}

// Area suja de uma edicao: so os segmentos que o no alterado pode influenciar, antes e depois.
// Quando a estrutura muda (inserir/remover no, fechar, trocar interpolacao) volta aos bounds
// completos - nao ha como saber quais segmentos deixaram de existir.
RectI SurgicalDirty(const LineworkStroke& before, const LineworkStroke& after) {
    if (!SameShapeStructure(before, after)) {
        return UnionRect(before.bounds, ComputeStrokeBounds(after));
    }
    const long influence = (after.interpolation == LineworkInterpolation::Linear)
        ? kLinearInfluence
        : kSmoothInfluence;
    RectI dirty;
    for (size_t i = 0; i < before.nodes.size(); ++i) {
        if (SameNode(before.nodes[i], after.nodes[i])) {
            continue;
        }
        for (long s = static_cast<long>(i) - influence; s <= static_cast<long>(i) + influence; ++s) {
            dirty = UnionRect(dirty, SegmentBounds(before, s));
            dirty = UnionRect(dirty, SegmentBounds(after, s));
        }
    }
    return dirty;
}

} // namespace

bool SameNode(const ControlNode& a, const ControlNode& b) noexcept {
    return a.position.x == b.position.x && a.position.y == b.position.y &&
           a.pressure == b.pressure && a.weight == b.weight && a.color == b.color &&
           SameTangent(a.tangent_in, b.tangent_in) && SameTangent(a.tangent_out, b.tangent_out);
}

void MapNode(ControlNode& node, const std::function<Vec2(Vec2)>& map) {
    const Vec2 moved = map(node.position);
    for (std::optional<Vec2>* tangent : {&node.tangent_in, &node.tangent_out}) {
        if (*tangent) {
            *tangent = map(node.position + **tangent) - moved;
        }
    }
    node.position = moved;
}

float EffectiveWidth(const ControlNode& node) noexcept {
    const float pressure = std::clamp(node.pressure, kLineworkMinPressure, kLineworkMaxPressure);
    return std::max(float{}, node.weight) * pressure;
}

bool IsValidStroke(const LineworkStroke& stroke) noexcept {
    if (stroke.nodes.empty()) {
        return false;
    }
    for (const ControlNode& n : stroke.nodes) {
        const bool finite = std::isfinite(n.position.x) && std::isfinite(n.position.y) &&
                            std::isfinite(n.pressure) && std::isfinite(n.weight);
        if (!finite) {
            return false;
        }
        if (std::abs(n.position.x) > kLineworkMaxAbsCoordinatePx ||
            std::abs(n.position.y) > kLineworkMaxAbsCoordinatePx) {
            return false;
        }
        if (n.weight < 0 || n.weight > kLineworkMaxWeightPx) {
            return false;
        }
        if (!IsValidTangent(n.tangent_in) || !IsValidTangent(n.tangent_out)) {
            return false;
        }
    }
    return true;
}

RectI UnionRect(const RectI& a, const RectI& b) noexcept {
    if (a.IsEmpty()) {
        return b;
    }
    if (b.IsEmpty()) {
        return a;
    }
    return RectI(std::min(a.x0, b.x0),
                 std::min(a.y0, b.y0),
                 std::max(a.x1, b.x1),
                 std::max(a.y1, b.y1));
}

RectI ComputeStrokeBounds(const LineworkStroke& stroke) {
    return StrokeBounds(stroke);
}

LineworkStrokeId LineworkModel::AddStroke(LineworkStroke stroke, size_t index) {
    // `stroke.id` de entrada é ignorado (AddStroke sempre gera um id novo).
    if (!IsValidStroke(stroke) || next_id_ >= kLineworkMaxStrokeId) {
        return kInvalidStrokeId;
    }
    const LineworkStrokeId id = next_id_;
    stroke.id = id;
    return InsertStroke(std::move(stroke), index) ? id : kInvalidStrokeId;
}

std::optional<RectI> LineworkModel::RemoveStroke(LineworkStrokeId id) {
    const size_t idx = IndexOf(id);
    if (idx == kNotFound) {
        return std::nullopt;
    }
    const RectI old_bounds = strokes_[idx].bounds;
    strokes_.erase(strokes_.begin() + static_cast<std::ptrdiff_t>(idx));
    return old_bounds;
}

std::optional<RectI> LineworkModel::ReplaceStroke(LineworkStrokeId id, LineworkStroke updated) {
    const size_t idx = IndexOf(id);
    if (idx == kNotFound || !IsValidStroke(updated)) {
        return std::nullopt;
    }
    const RectI dirty = SurgicalDirty(strokes_[idx], updated);
    updated.id = id;
    updated.bounds = ComputeStrokeBounds(updated);
    strokes_[idx] = std::move(updated);
    return dirty;
}

bool LineworkModel::InsertStroke(LineworkStroke stroke, size_t index) {
    if (stroke.id == kInvalidStrokeId || stroke.id >= kLineworkMaxStrokeId ||
        IndexOf(stroke.id) != kNotFound || !IsValidStroke(stroke)) {
        return false;
    }
    stroke.bounds = ComputeStrokeBounds(stroke);
    next_id_ = std::max(next_id_, stroke.id + 1);
    const size_t at = std::min(index, strokes_.size());
    strokes_.insert(strokes_.begin() + static_cast<std::ptrdiff_t>(at), std::move(stroke));
    return true;
}

bool LineworkModel::Assign(std::vector<LineworkStroke> strokes) {
    std::unordered_set<LineworkStrokeId> ids;
    ids.reserve(strokes.size());
    LineworkStrokeId next_id = next_id_;
    for (LineworkStroke& stroke : strokes) {
        if (stroke.id == kInvalidStrokeId || stroke.id >= kLineworkMaxStrokeId || !IsValidStroke(stroke) ||
            !ids.insert(stroke.id).second) {
            return false;
        }
        stroke.bounds = ComputeStrokeBounds(stroke);
        next_id = std::max(next_id, stroke.id + 1);
    }
    strokes_ = std::move(strokes);
    next_id_ = next_id;
    return true;
}

std::optional<size_t> LineworkModel::IndexOfStroke(LineworkStrokeId id) const noexcept {
    const size_t idx = IndexOf(id);
    if (idx == kNotFound) {
        return std::nullopt;
    }
    return idx;
}

void LineworkModel::Translate(double dx, double dy) {
    for (LineworkStroke& stroke : strokes_) {
        for (ControlNode& node : stroke.nodes) {
            // Clamp ao contrato de IsValidStroke: um no ja no limite (±2^24) somado a um crop
            // negativo sairia do intervalo e faria ReplaceStroke/InsertStroke (inclusive undo)
            // recusarem o traco em silencio. Fora do canvas, essa distorcao e invisivel.
            node.position = ClampToLimits(node.position + Vec2(dx, dy));
        }
        stroke.bounds = ComputeStrokeBounds(stroke);
    }
}

void LineworkModel::MapPositions(const std::function<Vec2(Vec2)>& map) {
    for (LineworkStroke& stroke : strokes_) {
        for (ControlNode& node : stroke.nodes) {
            MapNode(node, map);
            node.position = ClampToLimits(node.position);
        }
        stroke.bounds = ComputeStrokeBounds(stroke);
    }
}

size_t LineworkModel::Bytes() const noexcept {
    size_t bytes = sizeof(LineworkModel) + strokes_.capacity() * sizeof(LineworkStroke);
    for (const LineworkStroke& stroke : strokes_) {
        bytes += stroke.nodes.capacity() * sizeof(ControlNode);
    }
    return bytes;
}

void LineworkModel::EnsureNextIdAtLeast(LineworkStrokeId id) noexcept {
    if (id > next_id_ && id <= kLineworkMaxStrokeId) {
        next_id_ = id;
    }
}

const LineworkStroke* LineworkModel::FindStroke(LineworkStrokeId id) const noexcept {
    const size_t idx = IndexOf(id);
    return (idx == kNotFound) ? nullptr : &strokes_[idx];
}

RectI LineworkModel::TotalBounds() const noexcept {
    RectI total;
    for (const LineworkStroke& s : strokes_) {
        total = UnionRect(total, s.bounds);
    }
    return total;
}

size_t LineworkModel::IndexOf(LineworkStrokeId id) const noexcept {
    for (size_t i = 0; i < strokes_.size(); ++i) {
        if (strokes_[i].id == id) {
            return i;
        }
    }
    return kNotFound;
}

} // namespace Draw
