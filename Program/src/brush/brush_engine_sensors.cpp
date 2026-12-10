// Editor de pincel, bloco 5 (F21e) — sensores no motor. Um passo do traço lê as entradas (pressão,
// inclinação, velocidade, distância, direção, sorteio), passa pelas curvas e aplica os fatores no
// sorteio do carimbo (tamanho, opacidade, rotação, espalhamento, dureza, textura, matiz). Sem sensores,
// nada é lido nem sorteado e o carimbo sai como antes.
//
// Determinístico (I8): velocidade pelo `timestamp` dos pontos; sorteio por um gerador próprio, semeado
// pelo 1º ponto do traço com um sal (a sequência dos carimbos não muda).
#include "brush_engine.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

constexpr uint64_t kSensorSeedSalt = 0x5E7505E75E7505E7ull;
constexpr double kQuarterTurnRad = std::numbers::pi / 2;   // caneta deitada
constexpr double kFullTurnRad = 2 * std::numbers::pi;

} // namespace

void BrushEngine::BeginStrokeSensors(const StrokePoint& initial_pt) {
    sensor_rng_ = DabRng(StrokeSeed(initial_pt) ^ kSensorSeedSalt);
    sensor_has_prev_ = false;
    sensor_distance_ = 0;
    sensor_speed_ = 0;
    sensor_direction_ = 0;
    sensor_factors_ = SensorFactors{};
}

void BrushEngine::StepSensors(const StrokePoint& dab) {
    if (params_.sensors.empty()) {
        return;
    }
    if (sensor_has_prev_) {
        const Vec2 move = dab.pos - sensor_prev_.pos;
        const double step = move.Length();
        const double dt = dab.timestamp - sensor_prev_.timestamp;
        sensor_distance_ += step;
        if (dt > 0) {
            sensor_speed_ = std::clamp<double>(step / dt / kSensorSpeedForFull, 0, 1);
        }
        if (step > 0) {
            const double turns = std::atan2(move.y, move.x) / kFullTurnRad;
            sensor_direction_ = turns < 0 ? turns + 1 : turns;
        }
    }
    sensor_prev_ = dab;
    sensor_has_prev_ = true;

    SensorInputs in;
    in.pressure = ClampedPressure(dab.pressure);
    in.tilt = std::clamp<double>(dab.tilt / kQuarterTurnRad, 0, 1);
    in.speed = sensor_speed_;
    in.distance = std::clamp<double>(sensor_distance_ / (std::max<double>(params_.size, 1) * kSensorDistanceDiameters), 0, 1);
    in.direction = sensor_direction_;
    in.random = sensor_rng_.Unit();
    sensor_factors_ = EvaluateSensors(params_.sensors, in);
}

DabVariation BrushEngine::Sensed(DabVariation v) const noexcept {
    if (params_.sensors.empty()) {
        return v;
    }
    const SensorFactors& f = sensor_factors_;
    v.size_scale *= f.size;
    v.alpha_scale *= f.opacity;
    v.angle_rad += DegToRad(f.rotation_deg);
    v.offset = v.offset * f.scatter;
    v.hardness_scale *= f.hardness;
    v.texture_scale *= f.texture;
    if (f.hue_deg != 0) {
        v.has_color = true;
        v.hue_deg += f.hue_deg;
    }
    return v;
}

} // namespace Draw
