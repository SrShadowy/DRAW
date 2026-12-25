// LiquifySession — o que age depois que a caneta sai: a inércia (o gesto segue sozinho e perde
// força) e o ajuste da intensidade de tudo o que a sessão já deformou.
#include "liquify_session.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Draw {

bool LiquifySession::StartCoast(const LiquifyBrush& brush, Vec2 velocity, double pressure) {
    const int steps = static_cast<int>(std::lround(std::clamp(brush.momentum, 0.0, 1.0) * kLiquifyCoastMaxSteps));
    if (!in_gesture_ || steps <= 0 || !LiquifyModeWarps(brush.mode)) {
        return false;
    }
    if (brush.mode == LiquifyMode::Push && velocity.LengthSquared() <= 0) {
        return false;   // a caneta parou antes de sair: não há embalo para seguir
    }
    const double speed = velocity.Length();
    const double top_speed = brush.Radius() * kLiquifyCoastMaxSpeed;
    coast_.brush = brush;
    coast_.velocity = (speed > top_speed) ? velocity * (top_speed / speed) : velocity;
    coast_.pressure = pressure;
    coast_.total = steps;
    coast_.left = steps;
    return true;
}

RectI LiquifySession::CoastStep(Canvas& canvas) {
    if (!IsCoasting()) {
        return RectI();
    }
    const double remaining = static_cast<double>(coast_.left) / (coast_.total + 1);
    const double fade = remaining * remaining;
    --coast_.left;

    const Vec2 from = last_pos_;
    last_pos_ = from + coast_.velocity * fade;
    if (coast_.brush.mode == LiquifyMode::Push) {
        // O próprio passo já encurta: a força fica a do gesto.
        return RedrawArea(canvas, StampLiquifySegment(field_, coast_.brush, from, last_pos_, coast_.pressure));
    }
    LiquifyBrush faded = coast_.brush;
    faded.strength *= fade;
    return RedrawArea(canvas, StampLiquify(field_, faded, last_pos_, DirectionFor(faded), coast_.pressure));
}

RectI LiquifySession::Adjust(Canvas& canvas, double amount) {
    if (!CanAdjust()) {
        return RectI();
    }
    if (!adjusting_) {
        PushGesture();   // o ajuste inteiro é um gesto: Ctrl+Z volta aos 100%
        gestures_.back().tiles = touched_;
        adjusting_ = true;
    }
    adjust_amount_ = std::clamp(amount, 0.0, 1.0);
    field_ = gestures_.back().field_before.Scaled(adjust_amount_);
    return RedrawTiles(canvas, touched_);
}

} // namespace Draw
