#include "interpolator.hpp"
#include <cmath>
#include <algorithm>

namespace Draw {

void StrokeInterpolator::Reset() noexcept {
    has_prev_ = false;
    has_tangent_ = false;
    leftover_dist_ = 0.0;
}

void StrokeInterpolator::AddPoint(const StrokePoint& pt, double spacing_ratio, double base_brush_size,
                                  double min_size_ratio,
                                  const std::function<void(const StrokePoint& dab)>& on_dab) {
    if (!has_prev_) {
        has_prev_ = true;
        has_tangent_ = false;
        p_prev_ = pt;
        p_last_ = pt;
        on_dab(pt);
        leftover_dist_ = 0.0;
        return;
    }

    Vec2 delta = pt.pos - p_last_.pos;
    double dist = delta.Length();
    if (dist < 0.0001) {
        return;
    }

    Vec2 t_start = has_tangent_ ? tangent_last_ : delta;
    Vec2 t_end = delta;
    if (has_tangent_) {
        Vec2 total_delta = pt.pos - p_prev_.pos;
        t_end = total_delta * 0.5;
    }

    auto sample_curve = [&](double t) -> Vec2 {
        double t2 = t * t;
        double t3 = t2 * t;
        double h00 = 2.0 * t3 - 3.0 * t2 + 1.0;
        double h10 = t3 - 2.0 * t2 + t;
        double h01 = -2.0 * t3 + 3.0 * t2;
        double h11 = t3 - t2;
        return (p_last_.pos * h00) + (t_start * h10) + (pt.pos * h01) + (t_end * h11);
    };

    Vec2 c0 = p_last_.pos;
    Vec2 c1 = sample_curve(0.25);
    Vec2 c2 = sample_curve(0.50);
    Vec2 c3 = sample_curve(0.75);
    Vec2 c4 = pt.pos;
    double arc_len = (c1 - c0).Length() + (c2 - c1).Length() + (c3 - c2).Length() + (c4 - c3).Length();
    if (arc_len < 0.0001) {
        return;
    }

    double avg_p = (p_last_.pressure + pt.pressure) * 0.5;
    double size_factor = min_size_ratio + (1.0 - min_size_ratio) * avg_p;
    double dynamic_diam = std::max(0.5, base_brush_size * size_factor);

    // Ajuste adaptativo de espaçamento para pincéis de grande porte (> 200px):
    // Evita geração de centenas de dabs redundantes com sobreposição > 95%
    double effective_spacing = spacing_ratio;
    if (dynamic_diam > 200.0) {
        double t_size = std::clamp((dynamic_diam - 200.0) / 800.0, 0.0, 1.0);
        double min_spacing = 0.08 + 0.04 * t_size;
        effective_spacing = std::max(effective_spacing, min_spacing);
    }
    double step_size = std::max(0.2, dynamic_diam * effective_spacing);

    double current = step_size - leftover_dist_;
    while (current <= arc_len) {
        double t = current / arc_len;
        t = std::clamp(t, 0.0, 1.0);

        StrokePoint dab = StrokePoint::Lerp(p_last_, pt, t);
        dab.pos = sample_curve(t);
        on_dab(dab);

        current += step_size;
    }

    leftover_dist_ = arc_len - (current - step_size);
    p_prev_ = p_last_;
    p_last_ = pt;
    tangent_last_ = t_end;
    has_tangent_ = true;
}

void StrokeInterpolator::Finish(const std::function<void(const StrokePoint& dab)>& on_dab) {
    if (has_prev_ && leftover_dist_ > 0.05) {
        on_dab(p_last_);
    }
    Reset();
}

} // namespace Draw