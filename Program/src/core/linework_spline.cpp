#include "linework_spline.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr size_t kMinClosedNodes = 3;
// Teto de amostras por segmento: evita estouro de int e explosão de memória em corda absurda.
constexpr double kMaxSamplesPerSegment = 1 << 16;
// Margem além da meia espessura: 1 px para a borda antialiasing da rasterização.
constexpr int32_t kBoundsAaMarginPx = 1;

uint8_t LerpChannel(uint8_t a, uint8_t b, double t) noexcept {
    const double v = static_cast<double>(a) + (static_cast<double>(b) - static_cast<double>(a)) * t;
    return static_cast<uint8_t>(std::clamp<long>(std::lround(v), 0, 255));
}

Color32 LerpColor(Color32 a, Color32 b, double t) noexcept {
    return Color32(LerpChannel(a.r, b.r, t),
                   LerpChannel(a.g, b.g, t),
                   LerpChannel(a.b, b.b, t),
                   LerpChannel(a.a, b.a, t));
}

LineworkSample MakeSample(const Vec2& pos, const ControlNode& from, const ControlNode& to, double t) noexcept {
    const double width = static_cast<double>(EffectiveWidth(from)) +
                         (static_cast<double>(EffectiveWidth(to)) - static_cast<double>(EffectiveWidth(from))) * t;
    LineworkSample s;
    s.position = pos;
    s.radius = static_cast<float>(width / 2);
    s.color = LerpColor(from.color, to.color, t);
    return s;
}

LineworkSample NodeSample(const ControlNode& node) noexcept {
    return MakeSample(node.position, node, node, 0);
}

// Índice do nó vizinho: fechado dá a volta; aberto repete a ponta (nó fantasma).
size_t NeighborIndex(long idx, size_t count, bool closed) noexcept {
    const long n = static_cast<long>(count);
    if (closed) {
        return static_cast<size_t>(((idx % n) + n) % n);
    }
    return static_cast<size_t>(std::clamp<long>(idx, 0, n - 1));
}

bool IsClosed(const LineworkStroke& stroke) noexcept {
    return stroke.is_closed && stroke.nodes.size() >= kMinClosedNodes;
}

struct SegmentNodes {
    const ControlNode* before;
    const ControlNode* from;
    const ControlNode* to;
    const ControlNode* after;
};

SegmentNodes NodesForSegment(const LineworkStroke& stroke, size_t segment, bool closed) noexcept {
    const auto& nodes = stroke.nodes;
    const long i = static_cast<long>(segment);
    const size_t count = nodes.size();
    return SegmentNodes{&nodes[NeighborIndex(i - 1, count, closed)],
                         &nodes[NeighborIndex(i, count, closed)],
                         &nodes[NeighborIndex(i + 1, count, closed)],
                         &nodes[NeighborIndex(i + 2, count, closed)]};
}

long WrapSegment(long value, size_t segment_count, bool closed) noexcept {
    const long n = static_cast<long>(segment_count);
    if (closed) {
        return ((value % n) + n) % n;
    }
    return std::clamp<long>(value, 0, n - 1);
}

} // namespace

Vec2 CatmullRomPoint(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3, double t) noexcept {
    const double t2 = t * t;
    const double t3 = t2 * t;
    const Vec2 a = p1 * 2;
    const Vec2 b = (p2 - p0) * t;
    const Vec2 c = (p0 * 2 - p1 * 5 + p2 * 4 - p3) * t2;
    const Vec2 d = (p1 * 3 - p0 - p2 * 3 + p3) * t3;
    return (a + b + c + d) / 2;
}

size_t SegmentCount(const LineworkStroke& stroke) noexcept {
    if (stroke.nodes.size() < 2) {
        return 0;
    }
    return IsClosed(stroke) ? stroke.nodes.size() : stroke.nodes.size() - 1;
}

std::vector<LineworkSample> SampleSegment(const LineworkStroke& stroke, size_t segment) {
    std::vector<LineworkSample> out;
    if (segment >= SegmentCount(stroke)) {
        return out;
    }
    const bool closed = IsClosed(stroke);
    const bool linear = (stroke.interpolation == LineworkInterpolation::Linear);
    const SegmentNodes n = NodesForSegment(stroke, segment, closed);

    const double chord = (n.to->position - n.from->position).Length();
    const double wanted = std::ceil(chord / kLineworkSampleSpacingPx);
    const int steps = static_cast<int>(std::clamp(wanted, double{1}, kMaxSamplesPerSegment));
    for (int k = 1; k < steps; ++k) {
        const double t = static_cast<double>(k) / steps;
        const Vec2 pos = linear
            ? n.from->position + (n.to->position - n.from->position) * t
            : CatmullRomPoint(n.before->position, n.from->position, n.to->position, n.after->position, t);
        out.push_back(MakeSample(pos, *n.from, *n.to, t));
    }
    // Fronteira do segmento: o nó exato, sem erro de ponto flutuante da fórmula
    out.push_back(NodeSample(*n.to));
    return out;
}

std::vector<LineworkSample> SampleStroke(const LineworkStroke& stroke) {
    std::vector<LineworkSample> out;
    if (stroke.nodes.empty()) {
        return out;
    }
    if (SegmentCount(stroke) == 0) {
        out.push_back(NodeSample(stroke.nodes[0]));
        return out;
    }

    out.push_back(NodeSample(stroke.nodes[0]));
    for (size_t seg = 0; seg < SegmentCount(stroke); ++seg) {
        const std::vector<LineworkSample> part = SampleSegment(stroke, seg);
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

RectI BoundsOfSamples(const std::vector<LineworkSample>& samples) {
    if (samples.empty()) {
        return RectI();
    }

    double min_x = samples[0].position.x;
    double min_y = samples[0].position.y;
    double max_x = min_x;
    double max_y = min_y;
    float max_radius = 0;
    for (const LineworkSample& s : samples) {
        min_x = std::min(min_x, s.position.x);
        min_y = std::min(min_y, s.position.y);
        max_x = std::max(max_x, s.position.x);
        max_y = std::max(max_y, s.position.y);
        max_radius = std::max(max_radius, s.radius);
    }

    const double pad = std::ceil(static_cast<double>(max_radius)) + kBoundsAaMarginPx;
    return RectI(static_cast<int32_t>(std::floor(min_x - pad)),
                 static_cast<int32_t>(std::floor(min_y - pad)),
                 static_cast<int32_t>(std::ceil(max_x + pad)) + 1,
                 static_cast<int32_t>(std::ceil(max_y + pad)) + 1);
}

RectI SegmentBounds(const LineworkStroke& stroke, long segment) {
    if (stroke.nodes.empty()) {
        return RectI();
    }
    const size_t segments = SegmentCount(stroke);
    if (segments == 0) {
        return BoundsOfSamples({NodeSample(stroke.nodes[0])});
    }
    const bool closed = IsClosed(stroke);
    const size_t safe_segment = static_cast<size_t>(WrapSegment(segment, segments, closed));
    const SegmentNodes n = NodesForSegment(stroke, safe_segment, closed);

    std::vector<LineworkSample> samples;
    samples.push_back(NodeSample(*n.from));
    const std::vector<LineworkSample> part = SampleSegment(stroke, safe_segment);
    samples.insert(samples.end(), part.begin(), part.end());
    return BoundsOfSamples(samples);
}

} // namespace Draw
