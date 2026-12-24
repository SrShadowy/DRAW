#include "linework_editing.hpp"
#include "linework_spline.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

double DistanceToSegment(const Vec2& p, const Vec2& a, const Vec2& b) noexcept {
    const Vec2 ab = b - a;
    const double len_sq = ab.LengthSquared();
    if (len_sq <= 0) {
        return (p - a).Length();
    }
    const double t = std::clamp(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / len_sq, double{0}, double{1});
    return (p - (a + ab * t)).Length();
}

// RDP iterativo (pilha explícita): marca em `keep` os índices que sobrevivem.
void MarkRdp(const std::vector<FreehandPoint>& pts, double tolerance, std::vector<uint8_t>& keep) {
    std::vector<std::pair<size_t, size_t>> stack;
    stack.emplace_back(0, pts.size() - 1);
    while (!stack.empty()) {
        const auto [first, last] = stack.back();
        stack.pop_back();
        double worst = 0;
        size_t worst_idx = first;
        for (size_t i = first + 1; i < last; ++i) {
            const double d = DistanceToSegment(pts[i].position, pts[first].position, pts[last].position);
            if (d > worst) {
                worst = d;
                worst_idx = i;
            }
        }
        if (worst > tolerance) {
            keep[worst_idx] = 1;
            stack.emplace_back(first, worst_idx);
            stack.emplace_back(worst_idx, last);
        }
    }
}

ControlNode MakeNode(const FreehandPoint& p, float weight_px, Color32 color) {
    ControlNode n;
    n.position = p.position;
    n.pressure = std::clamp(p.pressure, kLineworkMinPressure, kLineworkMaxPressure);
    n.weight = weight_px;
    n.color = color;
    return n;
}

} // namespace

std::vector<ControlNode> BuildNodesFromFreehand(const std::vector<FreehandPoint>& points,
                                                float weight_px,
                                                Color32 color,
                                                double tolerance_px) {
    std::vector<ControlNode> nodes;
    if (points.empty()) {
        return nodes;
    }
    std::vector<uint8_t> keep(points.size(), 0);
    keep.front() = 1;
    keep.back() = 1;
    if (points.size() > 2) {
        MarkRdp(points, tolerance_px, keep);
    }
    for (size_t i = 0; i < points.size(); ++i) {
        if (keep[i]) {
            nodes.push_back(MakeNode(points[i], weight_px, color));
        }
    }
    return nodes;
}

std::optional<NodeHit> FindNearestNode(const LineworkModel& model, Vec2 pos, double max_distance) {
    std::optional<NodeHit> best;
    const auto& strokes = model.Strokes();
    for (auto it = strokes.rbegin(); it != strokes.rend(); ++it) {
        for (size_t i = 0; i < it->nodes.size(); ++i) {
            const double d = (it->nodes[i].position - pos).Length();
            if (d > max_distance) {
                continue;
            }
            if (!best || d < best->distance) {
                best = NodeHit{it->id, i, d};
            }
        }
    }
    return best;
}

std::optional<SegmentHit> FindSegmentAt(const LineworkModel& model, Vec2 pos, double tolerance) {
    const auto& strokes = model.Strokes();
    for (auto it = strokes.rbegin(); it != strokes.rend(); ++it) {
        const RectI& b = it->bounds;
        const bool near_bounds = pos.x >= b.x0 - tolerance && pos.x <= b.x1 + tolerance &&
                                 pos.y >= b.y0 - tolerance && pos.y <= b.y1 + tolerance;
        if (!near_bounds || it->nodes.empty()) {
            continue;
        }
        const size_t segments = SegmentCount(*it);
        LineworkSample last;
        last.position = it->nodes[0].position;
        last.radius = EffectiveWidth(it->nodes[0]) / 2;
        if (segments == 0) {
            if ((pos - last.position).Length() <= last.radius + tolerance) {
                return SegmentHit{it->id, 0};
            }
            continue;
        }
        // Folga até a borda: o menor valor é o trecho mais perto do cursor.
        double best = tolerance;
        std::optional<SegmentHit> hit;
        for (size_t segment = 0; segment < segments; ++segment) {
            for (const LineworkSample& sample : SampleSegment(*it, segment)) {
                const double gap = DistanceToSegment(pos, last.position, sample.position) -
                                   std::max(last.radius, sample.radius);
                last = sample;
                if (gap < best || (!hit && gap <= tolerance)) {
                    best = gap;
                    hit = SegmentHit{it->id, segment};
                }
            }
        }
        if (hit) {
            return hit;
        }
    }
    return std::nullopt;
}

std::vector<LineworkStroke> EraseSegment(const LineworkStroke& stroke, size_t segment) {
    constexpr size_t kMinNodesToKeep = 2;
    const size_t segments = SegmentCount(stroke);
    if (segment >= segments) {
        return {};
    }
    const auto& nodes = stroke.nodes;
    const auto cut = nodes.begin() + static_cast<std::ptrdiff_t>(segment) + 1;   // primeiro nó depois do corte
    std::vector<std::vector<ControlNode>> pieces;
    if (segments == nodes.size()) {   // fechado: abre no corte, começando pelo nó seguinte
        std::vector<ControlNode> opened(cut, nodes.end());
        opened.insert(opened.end(), nodes.begin(), cut);
        pieces.push_back(std::move(opened));
    } else {
        pieces.emplace_back(nodes.begin(), cut);
        pieces.emplace_back(cut, nodes.end());
    }
    std::vector<LineworkStroke> kept;
    for (std::vector<ControlNode>& piece : pieces) {
        if (piece.size() < kMinNodesToKeep) {
            continue;
        }
        LineworkStroke part;
        part.nodes = std::move(piece);
        part.interpolation = stroke.interpolation;
        kept.push_back(std::move(part));
    }
    return kept;
}

std::optional<LineworkStrokeId> FindStrokeAt(const LineworkModel& model, Vec2 pos, double tolerance) {
    const auto hit = FindSegmentAt(model, pos, tolerance);
    return hit ? std::optional<LineworkStrokeId>(hit->stroke) : std::nullopt;
}

} // namespace Draw
