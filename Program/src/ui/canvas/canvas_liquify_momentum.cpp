// CanvasLiquifyHandler — a inércia do liquify: a velocidade da caneta ao sair e os carimbos que
// seguem depois de soltar. Separado de canvas_liquify_handler.cpp por assunto.
#include "canvas_liquify_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_widget.hpp"
#include <algorithm>

namespace Draw {

void CanvasLiquifyHandler::TrackMotion(CanvasLiquifyState& state, const CanvasPointerEvent& ev) {
    std::vector<LiquifyMotionSample>& samples = state.motion;
    samples.push_back({ev.timestamp, ev.canvas_pos, state.pressure});
    DropOldMotion(state, ev.timestamp);
}

void CanvasLiquifyHandler::DropOldMotion(CanvasLiquifyState& state, double now) {
    std::erase_if(state.motion, [now](const LiquifyMotionSample& sample) {
        return now - sample.timestamp > kLiquifyVelocityWindowMs;
    });
}

bool CanvasLiquifyHandler::StartMomentum(CanvasWidget& w, const CanvasPointerEvent& ev) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.InGesture()) {
        return false;
    }
    // Caneta que parou antes de sair não tem mais amostra na janela: velocidade zero.
    DropOldMotion(state, ev.timestamp);
    Vec2 velocity;
    double pressure = state.pressure;
    if (!state.motion.empty()) {
        const LiquifyMotionSample& first = state.motion.front();
        const LiquifyMotionSample& last = state.motion.back();
        const double elapsed = last.timestamp - first.timestamp;
        if (elapsed > 0) {
            velocity = (last.pos - first.pos) * (kLiquifyDwellIntervalMs / elapsed);
        }
        // A pressão cai a zero ao levantar a caneta: vale a maior do trecho final.
        for (const LiquifyMotionSample& sample : state.motion) {
            pressure = std::max(pressure, sample.pressure);
        }
    }
    if (!state.session.StartCoast(state.brush, velocity, pressure)) {
        return false;
    }
    StartTimer(w);
    return true;
}

} // namespace Draw
