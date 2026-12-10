#include "stabilizer.hpp"
#include <cmath>
#include <algorithm>

namespace Draw {

Stabilizer::Stabilizer(StabilizerLevel level) noexcept {
    SetLevel(level);
    Reset();
}

void Stabilizer::SetLevel(StabilizerLevel level) noexcept {
    level_ = level;
    RecalculateFactor();
}

void Stabilizer::RecalculateFactor() noexcept {
    int32_t k = static_cast<int32_t>(level_);
    if (k <= 0) {
        tau_seconds_ = 0.0;
        return;
    }

    if (k <= 15) {
        // Níveis padrão 1 a 15: tau de ~19ms a ~284ms
        tau_seconds_ = 0.012 + 0.0072 * std::pow(static_cast<double>(k), 1.34);
    } else {
        // Níveis Super S-1 a S-7: tau de 0.375s a 0.945s
        int s = k - 15;
        tau_seconds_ = 0.28 + 0.095 * static_cast<double>(s);
    }
}

void Stabilizer::Reset() noexcept {
    is_first_point_ = true;
    current_pos_ = StrokePoint();
    raw_target_ = StrokePoint();
    last_timestamp_ = 0.0;
}

void Stabilizer::PushRawPoint(const StrokePoint& raw_pt) noexcept {
    raw_target_ = raw_pt;
    if (is_first_point_) {
        is_first_point_ = false;
        current_pos_ = raw_pt;
        last_timestamp_ = raw_pt.timestamp;
    }
}

bool Stabilizer::StepTowardsTarget(StrokePoint& out_pt) noexcept {
    if (is_first_point_) {
        return false;
    }

    if (level_ == StabilizerLevel::Off) {
        if (current_pos_.pos.x == raw_target_.pos.x &&
            current_pos_.pos.y == raw_target_.pos.y &&
            current_pos_.pressure == raw_target_.pressure) {
            return false;
        }
        current_pos_ = raw_target_;
        out_pt = current_pos_;
        return true;
    }

    // shortcut: fallback sem timestamp (8.33ms ~120Hz), remover quando todos os backends preencherem
    double dt = 0.0;
    if (raw_target_.timestamp > last_timestamp_) {
        dt = (raw_target_.timestamp - last_timestamp_) / 1000.0;
        last_timestamp_ = raw_target_.timestamp;
    } else {
        dt = 0.008333;
        last_timestamp_ += 8.333;
    }

    if (dt < 0.0005) {
        return false;
    }
    dt = std::min(dt, 0.05); // Evita saltos grandes por travamentos do SO

    double dx = raw_target_.pos.x - current_pos_.pos.x;
    double dy = raw_target_.pos.y - current_pos_.pos.y;
    double dist2 = dx * dx + dy * dy;
    double dp = std::abs(raw_target_.pressure - current_pos_.pressure);

    // Se a distância for sub-pixel ínfima, fixa diretamente no cursor
    if (dist2 < 0.04 && dp < 0.005) {
        if (dist2 > 0.0001 || dp > 0.0001) {
            current_pos_ = raw_target_;
            out_pt = current_pos_;
            return true;
        }
        return false;
    }

    // Filtro passa-baixa contínuo com convergência garantida mesmo parado
    double alpha = 1.0 - std::exp(-dt / tau_seconds_);
    alpha = std::clamp(alpha, 0.01, 1.0);

    // Passo mínimo para assegurar fechamento suave em direção ao cursor parado
    double dist = std::sqrt(dist2);
    if (dist > 0.001) {
        double min_step = std::min(dist, 0.40);
        double step_len = dist * alpha;
        if (step_len < min_step) {
            alpha = min_step / dist;
        }
    }

    current_pos_.pos.x += dx * alpha;
    current_pos_.pos.y += dy * alpha;
    current_pos_.pressure += (raw_target_.pressure - current_pos_.pressure) * std::min(1.0, alpha * 1.5);
    current_pos_.tilt = raw_target_.tilt;
    current_pos_.azimuth = raw_target_.azimuth;
    current_pos_.timestamp = raw_target_.timestamp;

    out_pt = current_pos_;
    return true;
}

bool Stabilizer::HasPendingDistance() const noexcept {
    if (level_ == StabilizerLevel::Off) {
        return false;
    }
    double dx = raw_target_.pos.x - current_pos_.pos.x;
    double dy = raw_target_.pos.y - current_pos_.pos.y;
    return (dx * dx + dy * dy) > 0.04;
}

StrokePoint Stabilizer::FlushStep() noexcept {
    double dx = raw_target_.pos.x - current_pos_.pos.x;
    double dy = raw_target_.pos.y - current_pos_.pos.y;
    double dist2 = dx * dx + dy * dy;

    if (dist2 <= 0.25) {
        current_pos_ = raw_target_;
        return current_pos_;
    }

    double step_factor = 0.45;
    current_pos_.pos.x += dx * step_factor;
    current_pos_.pos.y += dy * step_factor;
    current_pos_.pressure += (raw_target_.pressure - current_pos_.pressure) * step_factor;
    return current_pos_;
}

} // namespace Draw
