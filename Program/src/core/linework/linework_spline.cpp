#include "linework_spline.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace Draw {

namespace {

constexpr size_t kMinClosedNodes = 3;
// Teto de amostras por segmento: evita estouro de int e explosão de memória em corda absurda.
constexpr double kMaxSamplesPerSegment = 1 << 16;
// Teto do traço inteiro: com muitos nós o de cada segmento encolhe (sem descer do mínimo, que uma
// distância normal entre nós não alcança).
constexpr double kMaxSamplesPerStroke = 1 << 21;
constexpr double kMinSegmentSampleCap = 256;
// Folga, em pixels, ao decidir que um trecho não toca a área: raio mínimo, borda AA e arredondamento.
constexpr double kNearAreaSlackPx = 4;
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

namespace {

// Um segmento da curva e as amostras dele, numeradas de 0 (nó inicial) a `steps` (nó final).
struct SegmentCurve {
    SegmentCurve(const LineworkStroke& stroke, size_t segment)
        : n(NodesForSegment(stroke, segment, IsClosed(stroke))),
          p0(n.from->tangent_out ? n.to->position - *n.from->tangent_out * 2 : n.before->position),
          p3(n.to->tangent_in ? n.from->position + *n.to->tangent_in * 2 : n.after->position),
          linear(stroke.interpolation == LineworkInterpolation::Linear) {
        const double cap = std::clamp(kMaxSamplesPerStroke / static_cast<double>(SegmentCount(stroke)),
                                      kMinSegmentSampleCap, kMaxSamplesPerSegment);
        steps = static_cast<int>(std::clamp(std::ceil(LengthEstimate() / kLineworkSampleSpacingPx), double{1}, cap));
    }

    // A corda; com direção fixa, a linha dos pontos de controle: puxada pelas alças, a curva pode andar
    // muito mais do que a distância entre os nós.
    [[nodiscard]] double LengthEstimate() const noexcept {
        const Vec2 middle = n.to->position - n.from->position;
        if (linear || (!n.from->tangent_out && !n.to->tangent_in)) {
            return middle.Length();
        }
        constexpr double kBezierDegree = 3;
        const Vec2 start = (n.to->position - p0) / (kBezierDegree * 2);
        const Vec2 end = (p3 - n.from->position) / (kBezierDegree * 2);
        return start.Length() + (middle - start - end).Length() + end.Length();
    }

    [[nodiscard]] double ParameterAt(int k) const noexcept { return static_cast<double>(k) / steps; }

    // Nas pontas, o nó exato, sem erro de ponto flutuante da fórmula.
    [[nodiscard]] Vec2 PositionAt(int k) const noexcept {
        if (k == 0 || k == steps) {
            return (k == 0 ? n.from : n.to)->position;
        }
        return CurveAt(ParameterAt(k));
    }

    [[nodiscard]] Vec2 CurveAt(double t) const noexcept {
        return linear
            ? n.from->position + (n.to->position - n.from->position) * t
            : CatmullRomPoint(p0, n.from->position, n.to->position, p3, t);
    }

    [[nodiscard]] Vec2 TangentAt(double t) const noexcept {
        const Vec2& p1 = n.from->position;
        const Vec2& p2 = n.to->position;
        if (linear) {
            return p2 - p1;
        }
        const Vec2 b = p2 - p0;
        const Vec2 c = (p0 * 2 - p1 * 5 + p2 * 4 - p3) * (2 * t);
        const Vec2 d = (p1 * 3 - p0 - p2 * 3 + p3) * (3 * t * t);
        return (b + c + d) / 2;
    }

    [[nodiscard]] LineworkSample SampleAt(int k) const noexcept {
        if (k == 0 || k == steps) {
            return NodeSample(k == 0 ? *n.from : *n.to);
        }
        return MakeSample(PositionAt(k), *n.from, *n.to, ParameterAt(k));
    }

    // Distância máxima entre duas amostras vizinhas: a maior velocidade da curva (a dos trechos do
    // polígono de Bézier equivalente) dividida pelos passos.
    [[nodiscard]] double LongestStep() const noexcept {
        const Vec2 middle = n.to->position - n.from->position;
        if (linear) {
            return middle.Length() / steps;
        }
        constexpr double kBezierDegree = 3;
        const Vec2 start = (n.to->position - p0) / (kBezierDegree * 2);
        const Vec2 end = (p3 - n.from->position) / (kBezierDegree * 2);
        const double fastest = std::max({start.Length(), end.Length(), (middle - start - end).Length()});
        return fastest * kBezierDegree / steps;
    }

    // Parâmetros em que a curva para num dos eixos (raízes de c0 + c1·t + c2·t², a derivada).
    template <typename Visit>
    static void VisitTurns(double p0, double p1, double p2, double p3, const Visit& visit) {
        const double c0 = p2 - p0;
        const double c1 = 2 * (2 * p0 - 5 * p1 + 4 * p2 - p3);
        const double c2 = 3 * (3 * p1 - p0 - 3 * p2 + p3);
        const double discriminant = c1 * c1 - 4 * c2 * c0;
        if (discriminant < 0) {
            return;
        }
        const double q = -(c1 + std::copysign(std::sqrt(discriminant), c1)) / 2;
        if (c2 != 0) {
            visit(q / c2);
        }
        if (q != 0) {
            visit(c0 / q);
        }
    }

    // As amostras em que x ou y pode ser extremo no segmento: as pontas e as vizinhas de cada parada.
    template <typename Visit>
    void VisitExtremes(const Visit& visit) const {
        visit(PositionAt(0));
        visit(PositionAt(steps));
        if (linear) {
            return;
        }
        const auto around = [&](double t) {
            if (!(t > 0 && t < 1)) {
                return;
            }
            const int at = static_cast<int>(t * steps);
            for (int k = std::max(at - 1, 0); k <= std::min(at + 2, steps); ++k) {
                visit(PositionAt(k));
            }
        };
        VisitTurns(p0.x, n.from->position.x, n.to->position.x, p3.x, around);
        VisitTurns(p0.y, n.from->position.y, n.to->position.y, p3.y, around);
    }

    SegmentNodes n;
    // Os pontos de antes e de depois do segmento. Com a direção do nó fixada, o ponto que a produz.
    Vec2 p0;
    Vec2 p3;
    bool linear = false;
    int steps = 1;
};

// Retângulo que cresce com os pontos visitados e com a maior espessura.
struct BoundsBuilder {
    double min_x = std::numeric_limits<double>::infinity();
    double min_y = std::numeric_limits<double>::infinity();
    double max_x = -std::numeric_limits<double>::infinity();
    double max_y = -std::numeric_limits<double>::infinity();
    float max_radius = 0;

    void Add(const ControlNode& node) {
        AddPoint(node.position);
        max_radius = std::max(max_radius, NodeSample(node).radius);
    }

    void Add(const SegmentCurve& curve) {
        Add(*curve.n.from);
        Add(*curve.n.to);
        curve.VisitExtremes([this](const Vec2& p) { AddPoint(p); });
    }

    void AddPoint(const Vec2& p) {
        min_x = std::min(min_x, p.x);
        min_y = std::min(min_y, p.y);
        max_x = std::max(max_x, p.x);
        max_y = std::max(max_y, p.y);
    }

    [[nodiscard]] RectI Rect() const {
        const double pad = std::ceil(static_cast<double>(max_radius)) + kBoundsAaMarginPx;
        return RectI(static_cast<int32_t>(std::floor(min_x - pad)),
                     static_cast<int32_t>(std::floor(min_y - pad)),
                     static_cast<int32_t>(std::ceil(max_x + pad)) + 1,
                     static_cast<int32_t>(std::ceil(max_y + pad)) + 1);
    }
};

double DistanceToRect(const Vec2& p, const RectI& r) noexcept {
    const double dx = std::max({r.x0 - p.x, p.x - r.x1, 0.0});
    const double dy = std::max({r.y0 - p.y, p.y - r.y1, 0.0});
    return std::hypot(dx, dy);
}

} // namespace

std::vector<LineworkSample> SampleSegment(const LineworkStroke& stroke, size_t segment) {
    std::vector<LineworkSample> out;
    if (segment >= SegmentCount(stroke)) {
        return out;
    }
    const SegmentCurve curve(stroke, segment);
    out.reserve(static_cast<size_t>(curve.steps));
    for (int k = 1; k <= curve.steps; ++k) {
        out.push_back(curve.SampleAt(k));
    }
    return out;
}

LineworkSample SampleAt(const LineworkStroke& stroke, double param) {
    if (stroke.nodes.empty()) {
        return {};
    }
    const size_t segments = SegmentCount(stroke);
    if (segments == 0) {
        return NodeSample(stroke.nodes[0]);
    }
    const double turn = static_cast<double>(segments);
    double at = param;
    if (IsClosed(stroke)) {
        at = std::fmod(at, turn);
        at += at < 0 ? turn : double{0};
    }
    at = std::clamp(at, double{0}, turn);
    const size_t segment = std::min(static_cast<size_t>(at), segments - 1);
    const double t = at - static_cast<double>(segment);
    const SegmentCurve curve(stroke, segment);
    if (t <= 0 || t >= 1) {
        return NodeSample(t <= 0 ? *curve.n.from : *curve.n.to);
    }
    return MakeSample(curve.CurveAt(t), *curve.n.from, *curve.n.to, t);
}

Vec2 TangentAt(const LineworkStroke& stroke, size_t segment, double t) {
    return segment < SegmentCount(stroke) ? SegmentCurve(stroke, segment).TangentAt(t) : Vec2();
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

std::vector<std::vector<LineworkSample>> SampleStrokeNear(const LineworkStroke& stroke, const RectI& area) {
    std::vector<std::vector<LineworkSample>> runs;
    if (stroke.nodes.empty()) {
        return runs;
    }
    const size_t segments = SegmentCount(stroke);
    if (segments == 0) {
        runs.push_back({NodeSample(stroke.nodes[0])});
        return runs;
    }
    bool open = false;   // o último trecho termina na amostra k?
    for (size_t segment = 0; segment < segments; ++segment) {
        const SegmentCurve curve(stroke, segment);
        const double longest_step = curve.LongestStep();
        const double reach = std::max(NodeSample(*curve.n.from).radius, NodeSample(*curve.n.to).radius) +
                             kNearAreaSlackPx;
        int k = 0;
        while (k < curve.steps) {
            // Daqui, nem andando sempre na direção da área se chega nela antes de `skip` amostras.
            const double gap = DistanceToRect(curve.PositionAt(k), area) - reach;
            const int left = curve.steps - k;
            const int skip = (gap <= longest_step) ? 0 : static_cast<int>(std::min<double>(gap / longest_step, left));
            if (skip > 0) {
                k += skip;
                open = false;
                continue;
            }
            if (!open) {
                runs.push_back({curve.SampleAt(k)});
                open = true;
            }
            runs.back().push_back(curve.SampleAt(++k));
        }
    }
    return runs;
}

RectI StrokeBounds(const LineworkStroke& stroke) {
    if (stroke.nodes.empty()) {
        return RectI();
    }
    BoundsBuilder bounds;
    bounds.Add(stroke.nodes[0]);
    for (size_t segment = 0; segment < SegmentCount(stroke); ++segment) {
        bounds.Add(SegmentCurve(stroke, segment));
    }
    return bounds.Rect();
}

RectI SegmentBounds(const LineworkStroke& stroke, long segment) {
    if (stroke.nodes.empty()) {
        return RectI();
    }
    const size_t segments = SegmentCount(stroke);
    BoundsBuilder bounds;
    if (segments == 0) {
        bounds.Add(stroke.nodes[0]);
    } else {
        bounds.Add(SegmentCurve(stroke, static_cast<size_t>(WrapSegment(segment, segments, IsClosed(stroke)))));
    }
    return bounds.Rect();
}

} // namespace Draw
