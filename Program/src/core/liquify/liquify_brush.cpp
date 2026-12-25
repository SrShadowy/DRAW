#include "liquify_brush.hpp"
#include "liquify_noise.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Um carimbo já com os limites aplicados.
struct Stamp {
    LiquifyMode mode = LiquifyMode::Push;
    Vec2 center;
    Vec2 motion;
    double radius = 0;
    double amount = 0;     // força × pressão, de 0 a 1
    double hardness = 0;
    double distortion = 0;
};

[[nodiscard]] double Clamp01(double v) noexcept {
    const double lo = 0;
    const double hi = 1;
    return std::clamp(v, lo, hi);
}

// Peso do carimbo a `t` raios do centro: 1 no miolo duro, caindo suave até 0 na borda.
[[nodiscard]] double Falloff(double t, double hardness) noexcept {
    if (t >= 1) {
        return 0;
    }
    if (t <= hardness) {
        return 1;
    }
    const double u = (1 - t) / (1 - hardness);
    return u * u * (3 - 2 * u);
}

// Campo no ponto `pos` (px de canvas), interpolado entre os quatro nós em volta. `block` precisa
// cobrir o ponto; fora dele vale a borda.
[[nodiscard]] Vec2 SampleBlock(const LiquifyNodeBlock& block, Vec2 pos) noexcept {
    const double first = 0;
    const double last_x = block.Width() - 1;
    const double last_y = block.Height() - 1;
    const double u = std::clamp(pos.x / kLiquifyCellPx - block.nodes.x0, first, last_x);
    const double v = std::clamp(pos.y / kLiquifyCellPx - block.nodes.y0, first, last_y);
    const int32_t col = std::min(static_cast<int32_t>(u), block.Width() - 2);
    const int32_t row = std::min(static_cast<int32_t>(v), block.Height() - 2);
    const double fx = u - col;
    const double fy = v - row;

    const size_t top = static_cast<size_t>(row) * static_cast<size_t>(block.Width()) + static_cast<size_t>(col);
    const size_t bottom = top + static_cast<size_t>(block.Width());
    const auto lerp = [](double a, double b, double f) { return a + (b - a) * f; };
    const double x = lerp(lerp(block.dx[top], block.dx[top + 1], fx),
                          lerp(block.dx[bottom], block.dx[bottom + 1], fx), fy);
    const double y = lerp(lerp(block.dy[top], block.dy[top + 1], fx),
                          lerp(block.dy[bottom], block.dy[bottom + 1], fx), fy);
    return Vec2(x, y);
}

// Para onde olhar: o que aparece em p depois do carimbo estava em p - deslocamento antes dele.
// `rel` é a posição do nó em relação ao centro do carimbo.
[[nodiscard]] Vec2 SourceOffset(const Stamp& stamp, Vec2 rel, double weight) noexcept {
    switch (stamp.mode) {
        case LiquifyMode::Push:
            return stamp.motion * weight;
        case LiquifyMode::TwirlCW:
        case LiquifyMode::TwirlCCW: {
            const double turn = (stamp.mode == LiquifyMode::TwirlCW) ? 1 : -1;
            // Rotação exata só com contas básicas: t é a tangente de meio ângulo, que para ângulo
            // pequeno vale meio ângulo.
            const double t = turn * weight * kLiquifyTwirlPerStamp / 2;
            const double denom = 1 + t * t;
            const double cos_a = (1 - t * t) / denom;
            const double sin_a = 2 * t / denom;
            // O conteúdo vem do ponto girado no sentido contrário.
            const Vec2 from(rel.x * cos_a + rel.y * sin_a, rel.y * cos_a - rel.x * sin_a);
            return rel - from;
        }
        case LiquifyMode::Pinch:
            return rel * (-weight * kLiquifyScalePerStamp);
        case LiquifyMode::Bloat:
            return rel * (weight * kLiquifyScalePerStamp);
        case LiquifyMode::Crystals: {
            const double shard_px = std::max(kLiquifyCrystalMinShardPx, stamp.radius * kLiquifyCrystalShard);
            const LiquifyShard shard = LiquifyShardAt(stamp.center + rel, shard_px);
            return rel * (weight * kLiquifyCrystalPushPerStamp * shard.push) +
                   shard.lean * (weight * kLiquifyCrystalLeanPerStamp * stamp.radius);
        }
        case LiquifyMode::Edge: {
            // Só a distância até a linha encolhe; ao longo dela nada anda.
            const Vec2 normal(-stamp.motion.y, stamp.motion.x);
            const double across = (rel.x * normal.x + rel.y * normal.y) / normal.LengthSquared();
            return normal * (-across * weight * kLiquifyScalePerStamp);
        }
        case LiquifyMode::Restore:
        case LiquifyMode::Smooth:
            break;
    }
    return Vec2();
}

// Distorção: entorta e estica o deslocamento conforme o lugar. Onde ele é zero, continua zero.
[[nodiscard]] Vec2 Distort(const Stamp& stamp, Vec2 rel, Vec2 offset) noexcept {
    if (stamp.distortion <= 0) {
        return offset;
    }
    const double period = std::max(kLiquifyDistortionMinPeriodPx, stamp.radius * kLiquifyDistortionPeriod);
    const Vec2 wave = LiquifyWaveAt(stamp.center + rel, period) * stamp.distortion;
    return offset * (1 + wave.x) + Vec2(-offset.y, offset.x) * wave.y;
}

// Quão longe do nó o deslocamento sem distorção pode ir, em px.
[[nodiscard]] double PlainReach(const Stamp& stamp) noexcept {
    switch (stamp.mode) {
        case LiquifyMode::Push:
            return stamp.motion.Length();
        case LiquifyMode::TwirlCW:
        case LiquifyMode::TwirlCCW:
            return stamp.radius * kLiquifyTwirlPerStamp;
        case LiquifyMode::Pinch:
        case LiquifyMode::Bloat:
        case LiquifyMode::Edge:
            return stamp.radius * kLiquifyScalePerStamp;
        case LiquifyMode::Crystals:
            // O lado vale até 1 em cada eixo: a soma dos dois cobre a diagonal.
            return stamp.radius * (kLiquifyCrystalPushPerStamp + 2 * kLiquifyCrystalLeanPerStamp);
        case LiquifyMode::Restore:
        case LiquifyMode::Smooth:
            break;
    }
    return 0;
}

// Quão longe do nó o carimbo pode ir buscar o campo, em px. A distorção estica até o dobro e
// entorta até o tanto original.
[[nodiscard]] double Reach(const Stamp& stamp) noexcept {
    return PlainReach(stamp) * (1 + 2 * stamp.distortion);
}

// Média do nó com os oito vizinhos (o bloco tem uma margem de um nó em volta da área do carimbo).
[[nodiscard]] Vec2 NeighborMean(const LiquifyNodeBlock& block, int32_t gx, int32_t gy) noexcept {
    constexpr int kNeighborRadius = 1;
    constexpr double kNeighborCount = 9;
    double sum_x = 0;
    double sum_y = 0;
    for (int32_t oy = -kNeighborRadius; oy <= kNeighborRadius; ++oy) {
        const size_t row = block.Index(gx - kNeighborRadius, gy + oy);
        for (size_t ox = 0; ox <= static_cast<size_t>(2 * kNeighborRadius); ++ox) {
            sum_x += block.dx[row + ox];
            sum_y += block.dy[row + ox];
        }
    }
    return Vec2(sum_x / kNeighborCount, sum_y / kNeighborCount);
}

// O deslocamento do nó depois do carimbo.
[[nodiscard]] Vec2 NodeAfterStamp(const Stamp& stamp, const LiquifyNodeBlock& before, int32_t gx,
                                  int32_t gy, Vec2 rel, double weight, Vec2 old) noexcept {
    if (stamp.mode == LiquifyMode::Restore) {
        const Vec2 eased = old * (1 - weight);
        return (eased.LengthSquared() < kLiquifyRestoreSnapPx * kLiquifyRestoreSnapPx) ? Vec2() : eased;
    }
    if (stamp.mode == LiquifyMode::Smooth) {
        const Vec2 mean = NeighborMean(before, gx, gy);
        return old + (mean - old) * weight;
    }
    // Compõe com o que já havia: o conteúdo que chega aqui já vinha deslocado de onde estava.
    const Vec2 offset = Distort(stamp, rel, SourceOffset(stamp, rel, weight));
    const Vec2 node_pos(static_cast<double>(gx) * kLiquifyCellPx, static_cast<double>(gy) * kLiquifyCellPx);
    return SampleBlock(before, node_pos - offset) - offset;
}

[[nodiscard]] bool HasNothingToDo(const Stamp& stamp, const LiquifyField& field) noexcept {
    if (stamp.amount <= 0) {
        return true;
    }
    if (stamp.mode == LiquifyMode::Push || stamp.mode == LiquifyMode::Edge) {
        return stamp.motion.LengthSquared() <= 0;
    }
    return !LiquifyModeWarps(stamp.mode) && field.IsZero();
}

// Nós dentro da caixa do círculo do carimbo (semiaberta).
[[nodiscard]] RectI NodeRegion(const Stamp& stamp) noexcept {
    const auto node_of = [](double px) { return static_cast<int32_t>(std::floor(px / kLiquifyCellPx)); };
    return RectI(node_of(stamp.center.x - stamp.radius), node_of(stamp.center.y - stamp.radius),
                 node_of(stamp.center.x + stamp.radius) + 1, node_of(stamp.center.y + stamp.radius) + 1);
}

} // namespace

double LiquifyBrush::Radius() const noexcept {
    return std::clamp(size_px, kLiquifyMinSizePx, kLiquifyMaxSizePx) / 2;
}

RectI LiquifyUnite(const RectI& a, const RectI& b) noexcept {
    if (a.IsEmpty()) {
        return b;
    }
    if (b.IsEmpty()) {
        return a;
    }
    return RectI(std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1));
}

RectI StampLiquify(LiquifyField& field, const LiquifyBrush& brush, Vec2 center, Vec2 motion,
                   double pressure) {
    Stamp stamp;
    stamp.mode = brush.mode;
    stamp.center = center;
    stamp.motion = motion;
    stamp.radius = brush.Radius();
    stamp.amount = Clamp01(brush.strength) * (brush.pressure_strength ? Clamp01(pressure) : 1);
    stamp.hardness = Clamp01(brush.hardness);
    stamp.distortion = Clamp01(brush.distortion);
    if (HasNothingToDo(stamp, field)) {
        return RectI();
    }

    const RectI region = NodeRegion(stamp);
    const int32_t margin = static_cast<int32_t>(std::ceil(Reach(stamp) / kLiquifyCellPx)) + 1;
    LiquifyNodeBlock before;
    field.Gather(region.Expanded(margin), before);
    LiquifyNodeBlock after;
    field.Gather(region, after);

    const double radius_sq = stamp.radius * stamp.radius;
    bool changed = false;
    for (int32_t gy = region.y0; gy < region.y1; ++gy) {
        for (int32_t gx = region.x0; gx < region.x1; ++gx) {
            const Vec2 rel(static_cast<double>(gx) * kLiquifyCellPx - stamp.center.x,
                           static_cast<double>(gy) * kLiquifyCellPx - stamp.center.y);
            const double dist_sq = rel.LengthSquared();
            if (dist_sq >= radius_sq) {
                continue;
            }
            const double weight = Falloff(std::sqrt(dist_sq) / stamp.radius, stamp.hardness) * stamp.amount;
            if (weight <= 0) {
                continue;
            }
            const size_t at = after.Index(gx, gy);
            const Vec2 old(after.dx[at], after.dy[at]);
            const Vec2 fresh = NodeAfterStamp(stamp, before, gx, gy, rel, weight, old);
            const float new_dx = static_cast<float>(
                std::clamp(fresh.x, -kLiquifyMaxDisplacementPx, kLiquifyMaxDisplacementPx));
            const float new_dy = static_cast<float>(
                std::clamp(fresh.y, -kLiquifyMaxDisplacementPx, kLiquifyMaxDisplacementPx));
            changed = changed || new_dx != after.dx[at] || new_dy != after.dy[at];
            after.dx[at] = new_dx;
            after.dy[at] = new_dy;
        }
    }
    if (!changed) {
        return RectI();
    }
    field.Scatter(after, region);
    // Um nó vale até o nó vizinho: os pixels afetados vão uma célula além da área mexida.
    return RectI((region.x0 - 1) * kLiquifyCellPx + 1, (region.y0 - 1) * kLiquifyCellPx + 1,
                 region.x1 * kLiquifyCellPx, region.y1 * kLiquifyCellPx);
}

RectI StampLiquifySegment(LiquifyField& field, const LiquifyBrush& brush, Vec2 from, Vec2 to,
                          double pressure, Vec2 line) {
    const Vec2 delta = to - from;
    const double distance = delta.Length();
    if (distance <= 0) {
        return RectI();
    }
    const double step = std::max(kLiquifyMinStepPx, brush.Radius() * kLiquifySpacing);
    const int steps = std::clamp(static_cast<int>(std::ceil(distance / step)), 1, kLiquifyMaxStampsPerMove);
    const Vec2 motion = delta / steps;
    const Vec2 stamp_motion = (brush.mode == LiquifyMode::Edge) ? line : motion;
    RectI dirty;
    for (int i = 1; i <= steps; ++i) {
        dirty = LiquifyUnite(dirty, StampLiquify(field, brush, from + motion * i, stamp_motion, pressure));
    }
    return dirty;
}

} // namespace Draw
