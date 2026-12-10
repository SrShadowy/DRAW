#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Draw {

// Editor de pincel, bloco 5 (= F21e) — sensores com curva. Cada ligação liga uma ENTRADA do traço
// (pressão, inclinação, velocidade, distância, direção, sorteio; todas normalizadas em [0, 1]) a um
// ALVO do carimbo, passando por uma curva [0,1] → [0,1]. Nos alvos que multiplicam, o valor do pincel
// é multiplicado pela curva; na rotação e no matiz, a curva soma até uma volta (360°). Várias
// ligações no mesmo alvo se combinam (multiplicam ou somam). Lista vazia = o pincel de antes.
enum class SensorInput : uint8_t {
    Pressure = 0,
    Tilt,        // inclinação da caneta: 0 = em pé, 1 = deitada (90°)
    Speed,       // velocidade do traço, pelo timestamp dos eventos (I8)
    Distance,    // comprimento já percorrido no traço (cresce até kSensorDistanceDiameters diâmetros)
    Direction,   // direção do traço: 0 = para a direita, dando uma volta até 1
    Random       // sorteio por passo (gerador próprio, semente do traço)
};
inline constexpr uint8_t kMaxSensorInput = static_cast<uint8_t>(SensorInput::Random);

enum class SensorTarget : uint8_t {
    Size = 0,
    Opacity,
    Rotation,          // soma: curva × 360°
    Scatter,
    Hardness,
    TextureStrength,
    Hue                // soma: curva × 360°
};
inline constexpr uint8_t kMaxSensorTarget = static_cast<uint8_t>(SensorTarget::Hue);

inline constexpr size_t kMaxSensorLinks = 16;
inline constexpr size_t kMinCurvePoints = 2;
inline constexpr size_t kMaxCurvePoints = 8;
inline constexpr double kSensorSpeedForFull = 3;        // px por ms que dá velocidade 1
inline constexpr double kSensorDistanceDiameters = 20;  // distância 1 depois de 20 diâmetros

struct CurvePoint {
    double x = 0;
    double y = 0;
    bool operator==(const CurvePoint&) const = default;
};

struct SensorLink {
    SensorTarget target = SensorTarget::Size;
    SensorInput input = SensorInput::Pressure;
    std::vector<CurvePoint> curve{{0, 0}, {1, 1}};   // ordenada por x
    bool operator==(const SensorLink&) const = default;
};

struct SensorInputs {
    double pressure = 1;
    double tilt = 0;
    double speed = 0;
    double distance = 0;
    double direction = 0;
    double random = 0;
};

// Identidade = nenhum efeito (× 1, + 0).
struct SensorFactors {
    double size = 1;
    double opacity = 1;
    double rotation_deg = 0;
    double scatter = 1;
    double hardness = 1;
    double texture = 1;
    double hue_deg = 0;
};

// Curva linear por partes (pontos ordenados por x); fora dos pontos, o valor da ponta. Sem pontos, y = x.
[[nodiscard]] double EvaluateCurve(const std::vector<CurvePoint>& curve, double x) noexcept;
[[nodiscard]] SensorFactors EvaluateSensors(const std::vector<SensorLink>& links, const SensorInputs& in) noexcept;
// Lista válida (quantidade, faixas, curva ordenada)? Usado na leitura do JSON e do coop.
[[nodiscard]] bool IsValidSensorList(const std::vector<SensorLink>& links) noexcept;

} // namespace Draw
