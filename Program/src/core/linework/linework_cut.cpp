#include "linework_cut.hpp"
#include "linework_editing.hpp"
#include "linework_spline.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kBoundaryBisections = 12;       // o corte fica certo a menos de 1/4000 do passo da amostra
constexpr int kLengthProbes = 12;            // pontos por segmento ao medir o comprimento de um pedaço
constexpr double kSameTangentPx = 1e-6;

ControlNode NodeAt(const LineworkStroke& stroke, double param) {
    const size_t count = stroke.nodes.size();
    const double whole = std::floor(param);
    const double t = param - whole;
    const size_t from = static_cast<size_t>(whole) % count;
    if (t <= 0) {
        ControlNode node = stroke.nodes[from];
        node.tangent_in.reset();
        node.tangent_out.reset();
        return node;
    }
    const ControlNode& a = stroke.nodes[from];
    const ControlNode& b = stroke.nodes[(from + 1) % count];
    const LineworkSample sample = SampleAt(stroke, param);
    ControlNode node;
    node.position = sample.position;
    node.color = sample.color;
    node.weight = static_cast<float>(a.weight + (static_cast<double>(b.weight) - a.weight) * t);
    // A espessura vista é peso × pressão, e é ela que segue em linha reta entre os nós.
    const float width = sample.radius * 2;
    node.pressure = node.weight > 0 ? std::clamp(width / node.weight, kLineworkMinPressure, kLineworkMaxPressure)
                                    : a.pressure;
    return node;
}

// A direção que os vizinhos dão ao nó (Catmull-Rom). O aberto repete a ponta.
Vec2 AutomaticTangent(const LineworkStroke& stroke, size_t node) {
    const size_t count = stroke.nodes.size();
    const bool wraps = SegmentCount(stroke) == count;
    const size_t before = node > 0 ? node - 1 : (wraps ? count - 1 : node);
    const size_t after = node + 1 < count ? node + 1 : (wraps ? 0 : node);
    return (stroke.nodes[after].position - stroke.nodes[before].position) / 2;
}

// Solta as direções fixas que os vizinhos já dariam: o nó volta a acompanhá-los na edição.
void ReleaseTangents(LineworkStroke& stroke) {
    for (size_t i = 0; i < stroke.nodes.size(); ++i) {
        const Vec2 automatic = AutomaticTangent(stroke, i);
        for (std::optional<Vec2>* tangent : {&stroke.nodes[i].tangent_in, &stroke.nodes[i].tangent_out}) {
            if (*tangent && (**tangent - automatic).Length() <= kSameTangentPx) {
                tangent->reset();
            }
        }
    }
}

// O traço que passa por `params` (em ordem, com todos os nós originais do caminho) e desenha a mesma curva.
LineworkStroke StrokeThrough(const LineworkStroke& original, const std::vector<double>& params, bool closed) {
    LineworkStroke out;
    out.interpolation = original.interpolation;
    out.is_closed = closed;
    out.nodes.reserve(params.size());
    for (const double param : params) {
        out.nodes.push_back(NodeAt(original, param));
    }
    if (original.interpolation == LineworkInterpolation::Linear) {
        return out;
    }
    const size_t original_segments = SegmentCount(original);
    const size_t segments = closed ? params.size() : params.size() - 1;
    for (size_t i = 0; i < segments; ++i) {
        const double whole = std::floor(params[i]);
        const double next = i + 1 < params.size() ? params[i + 1] : params[0] + static_cast<double>(original_segments);
        const size_t segment = static_cast<size_t>(whole) % original_segments;
        const double length = next - params[i];
        out.nodes[i].tangent_out = TangentAt(original, segment, params[i] - whole) * length;
        out.nodes[(i + 1) % params.size()].tangent_in = TangentAt(original, segment, next - whole) * length;
    }
    ReleaseTangents(out);
    return out;
}

// Nós do pedaço [from, to]: as duas pontas e os originais entre elas.
std::vector<double> PieceParams(const CurveRange& piece) {
    std::vector<double> params{piece.from};
    for (double node = std::floor(piece.from) + 1; node < piece.to; ++node) {
        params.push_back(node);
    }
    params.push_back(piece.to);
    return params;
}

// Comprimento do pedaço, só até passar do mínimo que o faz ficar.
bool LongEnough(const LineworkStroke& stroke, const CurveRange& piece) {
    double length = 0;
    Vec2 last = SampleAt(stroke, piece.from).position;
    const int steps = static_cast<int>(std::ceil(piece.to - piece.from)) * kLengthProbes;
    for (int i = 1; i <= steps && length < kLineworkMinPiecePx; ++i) {
        const Vec2 next = SampleAt(stroke, piece.from + (piece.to - piece.from) * i / steps).position;
        length += (next - last).Length();
        last = next;
    }
    return length >= kLineworkMinPiecePx;
}

// Os trechos que ficam. No fechado, o que passa pela emenda sai inteiro, com parâmetro além da volta.
std::vector<CurveRange> KeptRanges(double end, bool closed, const std::vector<CurveRange>& erased) {
    std::vector<CurveRange> kept;
    if (closed) {
        for (size_t i = 0; i < erased.size(); ++i) {
            const bool last = i + 1 == erased.size();
            kept.push_back({erased[i].to, last ? erased.front().from + end : erased[i + 1].from});
        }
        return kept;
    }
    double from = 0;
    for (const CurveRange& gap : erased) {
        kept.push_back({from, gap.from});
        from = gap.to;
    }
    kept.push_back({from, end});
    return kept;
}

bool FarFrom(const RectI& box, Vec2 a, Vec2 b, double radius) {
    return std::max(a.x, b.x) + radius < box.x0 || std::min(a.x, b.x) - radius > box.x1 ||
           std::max(a.y, b.y) + radius < box.y0 || std::min(a.y, b.y) - radius > box.y1;
}

} // namespace

std::vector<CurveRange> RangesUnderBrush(const LineworkStroke& stroke, Vec2 from, Vec2 to, double radius) {
    std::vector<CurveRange> ranges;
    if (stroke.nodes.empty() || FarFrom(stroke.bounds, from, to, radius)) {
        return ranges;
    }
    const auto covered = [&](const LineworkSample& sample) {
        return DistanceToSegment(sample.position, from, to) <= radius + sample.radius;
    };
    const size_t segments = SegmentCount(stroke);
    if (segments == 0) {
        if (DistanceToSegment(stroke.nodes[0].position, from, to) <= radius + EffectiveWidth(stroke.nodes[0]) / 2) {
            ranges.push_back({});
        }
        return ranges;
    }
    // O ponto exato em que a borda da borracha cruza a linha, entre uma amostra fora e uma dentro.
    const auto boundary = [&](double outside, double inside) {
        for (int i = 0; i < kBoundaryBisections; ++i) {
            const double middle = (outside + inside) / 2;
            (covered(SampleAt(stroke, middle)) ? inside : outside) = middle;
        }
        return inside;
    };
    for (size_t segment = 0; segment < segments; ++segment) {
        if (FarFrom(SegmentBounds(stroke, static_cast<long>(segment)), from, to, radius)) {
            continue;
        }
        const std::vector<LineworkSample> samples = SampleSegment(stroke, segment);
        const double base = static_cast<double>(segment);
        double previous = base;
        bool was_covered = covered(SampleAt(stroke, base));
        double start = base;
        for (size_t k = 0; k < samples.size(); ++k) {
            const double param = base + static_cast<double>(k + 1) / static_cast<double>(samples.size());
            const bool is_covered = covered(samples[k]);
            if (is_covered && !was_covered) {
                start = boundary(previous, param);
            } else if (!is_covered && was_covered) {
                ranges.push_back({start, boundary(param, previous)});
            }
            was_covered = is_covered;
            previous = param;
        }
        if (was_covered) {
            ranges.push_back({start, base + 1});
        }
    }
    return ranges;
}

void MergeRanges(std::vector<CurveRange>& ranges, const std::vector<CurveRange>& added) {
    ranges.insert(ranges.end(), added.begin(), added.end());
    std::sort(ranges.begin(), ranges.end(), [](const CurveRange& a, const CurveRange& b) { return a.from < b.from; });
    std::vector<CurveRange> merged;
    for (const CurveRange& range : ranges) {
        if (!merged.empty() && range.from <= merged.back().to) {
            merged.back().to = std::max(merged.back().to, range.to);
        } else {
            merged.push_back(range);
        }
    }
    ranges = std::move(merged);
}

std::vector<LineworkStroke> RemainingPieces(const LineworkStroke& stroke, const std::vector<CurveRange>& erased) {
    if (erased.empty()) {
        return {stroke};
    }
    const size_t segments = SegmentCount(stroke);
    if (segments == 0) {
        return {};
    }
    const bool closed = segments == stroke.nodes.size();
    std::vector<LineworkStroke> pieces;
    for (const CurveRange& kept : KeptRanges(static_cast<double>(segments), closed, erased)) {
        if (kept.to <= kept.from || !LongEnough(stroke, kept)) {
            continue;
        }
        pieces.push_back(StrokeThrough(stroke, PieceParams(kept), /*closed=*/false));
    }
    return pieces;
}

std::optional<CurveHit> FindCurvePoint(const LineworkModel& model, Vec2 pos, double tolerance) {
    const auto hit = FindSegmentAt(model, pos, tolerance);
    if (!hit) {
        return std::nullopt;
    }
    const LineworkStroke& stroke = *model.FindStroke(hit->stroke);
    CurveHit best{hit->stroke, static_cast<double>(hit->segment), stroke.nodes[hit->segment].position};
    const std::vector<LineworkSample> samples = SampleSegment(stroke, hit->segment);
    double nearest = (best.position - pos).Length();
    for (size_t k = 0; k < samples.size(); ++k) {
        const double distance = (samples[k].position - pos).Length();
        if (distance < nearest) {
            nearest = distance;
            best.param = static_cast<double>(hit->segment) + static_cast<double>(k + 1) / static_cast<double>(samples.size());
            best.position = samples[k].position;
        }
    }
    return best;
}

NodeInsertion InsertNodeAt(const LineworkStroke& stroke, double param) {
    const size_t segments = SegmentCount(stroke);
    const double end = static_cast<double>(segments);
    const bool on_node = param == std::floor(param);
    if (segments == 0 || on_node || param < 0 || param > end) {
        const double nearest = std::clamp(std::round(param), double{0}, static_cast<double>(stroke.nodes.size() - 1));
        return {stroke, static_cast<size_t>(nearest)};
    }
    std::vector<double> params;
    params.reserve(stroke.nodes.size() + 1);
    for (size_t i = 0; i < stroke.nodes.size(); ++i) {
        params.push_back(static_cast<double>(i));
    }
    params.insert(std::upper_bound(params.begin(), params.end(), param), param);
    const bool closed = segments == stroke.nodes.size();
    return {StrokeThrough(stroke, params, closed), static_cast<size_t>(param) + 1};
}

LineworkStroke WithoutNode(const LineworkStroke& stroke, size_t node) {
    LineworkStroke out = stroke;
    const size_t count = stroke.nodes.size();
    if (node >= count) {
        return out;
    }
    // Quem ficar de frente para o vão volta a seguir os vizinhos.
    out.nodes[(node + count - 1) % count].tangent_out.reset();
    out.nodes[(node + 1) % count].tangent_in.reset();
    out.nodes.erase(out.nodes.begin() + static_cast<std::ptrdiff_t>(node));
    ReleaseTangents(out);
    return out;
}

} // namespace Draw
