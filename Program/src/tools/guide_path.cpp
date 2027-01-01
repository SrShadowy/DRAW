#include "guide_path.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace Draw {

namespace {

// Quanto a linha quebrada pode se afastar da curva de verdade, em px de canvas.
constexpr double kFlatTolerancePx = 0.05;
constexpr int kMaxFlatDepth = 12;
constexpr int kEllipsePieces = 8;
// Cada trecho da curva é cortado ao meio antes de medir: num "S" o meio cai em cima da corda.
constexpr int kCurvePiecesPerSpan = 4;
// Alcance de Follow: quantos px do caminho valem cada px de distância até o ponteiro. Com 2, o
// traço acompanha até o lado oposto de um círculo e não pula entre as pernas de um "U" fundo.
constexpr double kFollowReach = 2.0;
constexpr double kPathEpsilonPx = 1e-6;

[[nodiscard]] double DistanceToChord(Vec2 p, Vec2 a, Vec2 b) noexcept {
    const Vec2 chord = b - a;
    const double length = chord.Length();
    if (length < kPathEpsilonPx) {
        return (p - a).Length();
    }
    return std::abs(chord.x * (p.y - a.y) - chord.y * (p.x - a.x)) / length;
}

// Acrescenta a `out` os pontos de `at` em (t0, t1], cortando ao meio até a corda servir.
template <typename Curve>
void Flatten(const Curve& at, double t0, Vec2 p0, double t1, Vec2 p1, int depth, std::vector<Vec2>& out) {
    const double middle_t = std::midpoint(t0, t1);
    const Vec2 middle = at(middle_t);
    if (depth < kMaxFlatDepth && DistanceToChord(middle, p0, p1) > kFlatTolerancePx) {
        Flatten(at, t0, p0, middle_t, middle, depth + 1, out);
        Flatten(at, middle_t, middle, t1, p1, depth + 1, out);
        return;
    }
    out.push_back(p1);
}

template <typename Curve>
void FlattenPieces(const Curve& at, double t_end, int pieces, std::vector<Vec2>& out) {
    Vec2 from = at(0);
    for (int i = 0; i < pieces; ++i) {
        const double t0 = t_end * i / pieces;
        const double t1 = t_end * (i + 1) / pieces;
        const Vec2 to = at(t1);
        Flatten(at, t0, from, t1, to, 0, out);
        from = to;
    }
}

// Passo de tempo entre dois nós (Catmull-Rom centrípeta: nós perto um do outro não fazem laço).
[[nodiscard]] double NodeStep(Vec2 a, Vec2 b) noexcept {
    return std::max(std::sqrt((b - a).Length()), kPathEpsilonPx);
}

// Velocidade da curva no nó `b`, entre os vizinhos `a` e `c`, por unidade de tempo.
[[nodiscard]] Vec2 NodeVelocity(Vec2 a, Vec2 b, Vec2 c) noexcept {
    const double before = NodeStep(a, b);
    const double after = NodeStep(b, c);
    return (b - a) / before - (c - a) / (before + after) + (c - b) / after;
}

[[nodiscard]] Vec2 Hermite(Vec2 a, Vec2 leave, Vec2 b, Vec2 arrive, double t) noexcept {
    const double t2 = t * t;
    const double t3 = t2 * t;
    const double to_b = 3 * t2 - 2 * t3;
    return a * (1 - to_b) + b * to_b + leave * (t3 - 2 * t2 + t) + arrive * (t3 - t2);
}

} // namespace

Vec2 GuideEllipse::At(double t) const noexcept {
    const double x = radius_x * std::cos(t);
    const double y = radius_y * std::sin(t);
    const double c = std::cos(angle_rad);
    const double s = std::sin(angle_rad);
    return center + Vec2(x * c - y * s, x * s + y * c);
}

GuidePath GuidePath::OfEllipse(const GuideEllipse& ellipse) {
    GuidePath path;
    path.closed_ = true;
    path.points_.push_back(ellipse.At(0));
    FlattenPieces([&ellipse](double t) { return ellipse.At(t); }, 2 * kPi, kEllipsePieces, path.points_);
    path.points_.back() = path.points_.front();   // fecha exatamente
    path.Measure();
    return path;
}

GuidePath GuidePath::OfCurve(std::span<const Vec2> nodes) {
    GuidePath path;
    if (nodes.size() < 2) {
        return path;
    }
    path.points_.push_back(nodes.front());
    path.node_points_.push_back(0);
    const size_t last = nodes.size() - 1;
    for (size_t i = 0; i < last; ++i) {
        const Vec2 a = nodes[i];
        const Vec2 b = nodes[i + 1];
        const double step = NodeStep(a, b);
        Vec2 leave = b - a;
        Vec2 arrive = b - a;
        if (i > 0) {
            leave = NodeVelocity(nodes[i - 1], a, b) * step;
        }
        if (i + 1 < last) {
            arrive = NodeVelocity(a, b, nodes[i + 2]) * step;
        }
        // Nas pontas não há vizinho: a curva entra como parábola, sem trecho reto no fim.
        if (i == 0 && last > 1) {
            leave = (b - a) * 2 - arrive;
        }
        if (i + 1 == last && last > 1) {
            arrive = (b - a) * 2 - leave;
        }
        FlattenPieces([&](double t) { return Hermite(a, leave, b, arrive, t); }, 1, kCurvePiecesPerSpan,
                      path.points_);
        path.node_points_.push_back(path.points_.size() - 1);
    }
    path.Measure();
    return path;
}

void GuidePath::Measure() {
    along_.assign(points_.size(), 0);
    for (size_t i = 1; i < points_.size(); ++i) {
        along_[i] = along_[i - 1] + (points_[i] - points_[i - 1]).Length();
    }
}

Vec2 GuidePath::At(double along) const noexcept {
    if (Empty()) {
        return points_.empty() ? Vec2() : points_.front();
    }
    const double length = Length();
    if (closed_ && length > 0) {
        along -= std::floor(along / length) * length;
    }
    along = std::clamp(along, 0.0, length);
    const auto next = std::upper_bound(along_.begin() + 1, along_.end() - 1, along);
    const size_t i = static_cast<size_t>(next - along_.begin());
    const double piece = along_[i] - along_[i - 1];
    if (piece <= 0) {
        return points_[i];
    }
    return points_[i - 1] + (points_[i] - points_[i - 1]) * ((along - along_[i - 1]) / piece);
}

// `low`..`high` fica dentro de uma volta: no fechado pode começar antes de 0 ou passar do fim.
GuidePath::Place GuidePath::NearestBetween(double low, double high, Vec2 p) const noexcept {
    const double length = Length();
    double lap = closed_ && length > 0 ? std::floor(low / length) * length : 0;
    const auto next = std::upper_bound(along_.begin() + 1, along_.end() - 1, low - lap);
    size_t i = static_cast<size_t>(next - along_.begin());
    Place best{low, (p - At(low)).Length()};
    while (lap + along_[i - 1] <= high) {
        const Vec2 a = points_[i - 1];
        const Vec2 run = points_[i] - a;
        const double piece = along_[i] - along_[i - 1];
        if (piece > 0) {
            const Vec2 delta = p - a;
            const double projected = (delta.x * run.x + delta.y * run.y) / piece;
            const double first = std::max(0.0, low - lap - along_[i - 1]);
            const double end = std::min(piece, high - lap - along_[i - 1]);
            const double on_piece = std::clamp(projected, first, std::max(first, end));
            const double distance = (p - (a + run * (on_piece / piece))).Length();
            if (distance < best.distance) {
                best = {lap + along_[i - 1] + on_piece, distance};
            }
        }
        ++i;
        if (i == points_.size()) {
            if (!closed_) {
                break;
            }
            i = 1;
            lap += length;
        }
    }
    return best;
}

double GuidePath::Nearest(Vec2 p) const noexcept {
    return Empty() || Length() <= 0 ? 0 : NearestBetween(0, Length(), p).along;
}

double GuidePath::Follow(double from, Vec2 p) const noexcept {
    const double length = Length();
    if (length <= 0) {
        return from;
    }
    Place here{from, (p - At(from)).Length()};
    while (true) {
        const double reach = std::min(here.distance * kFollowReach, closed_ ? length / 2 : length);
        const double low = closed_ ? here.along - reach : std::max(here.along - reach, 0.0);
        const double high = closed_ ? here.along + reach : std::min(here.along + reach, length);
        const Place next = NearestBetween(low, high, p);
        // Cada volta chega mais perto; quando não chega, é aqui (e no empate fica onde estava).
        if (next.distance > here.distance - kPathEpsilonPx) {
            return here.along;
        }
        here = next;
    }
}

size_t GuidePath::CurveSpanAt(double along) const noexcept {
    for (size_t i = 1; i + 1 < node_points_.size(); ++i) {
        if (along < along_[node_points_[i]]) {
            return i - 1;
        }
    }
    return node_points_.size() < 2 ? 0 : node_points_.size() - 2;
}

} // namespace Draw
