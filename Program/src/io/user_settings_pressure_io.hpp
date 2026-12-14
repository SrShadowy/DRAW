#pragma once

#include "../brush/brush_sensors.hpp"

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <vector>

namespace Draw {

// F49 — curva de pressão da mesa (`brush/pressure_curve.hpp`). Apêndice no FIM do settings.bin,
// depois do de recentes (F50): um build anterior ignora os bytes extras; sem o apêndice, a curva
// é a de fábrica.
inline constexpr char kPressureChunkMagic[8] = {'D', 'R', 'A', 'W', 'P', 'R', 'S', '1'};
inline constexpr uint32_t kPressureChunkVersion = 1;

class UserSettingsPressureIO {
public:
    // Nada é escrito com a curva de fábrica ou inválida (arquivo idêntico ao de antes da F49).
    static void Write(std::ostream& out, const std::vector<CurvePoint>& curve);
    // Ausente, de outra versão, truncado, com CRC errado ou curva inválida devolve false sem tocar
    // em `out`.
    static bool Read(const uint8_t* data, size_t size, std::vector<CurvePoint>& out);
};

} // namespace Draw
