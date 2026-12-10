#pragma once

#include "../brush/stroke_auto_shape.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// F26 — anexo da forma automática no settings.bin, depois do da paleta (F30). Só é gravado fora do
// padrão; leitor antigo ignora bytes extras, e arquivo sem ele lê o padrão.
inline constexpr char kAutoShapeChunkMagic[8] = {'D', 'R', 'A', 'W', 'S', 'H', 'P', '1'};
inline constexpr uint32_t kAutoShapeChunkVersion = 1;

class UserSettingsShapeIO {
public:
    static void Write(std::ostream& out, const AutoShapeSettings& settings);
    // false = ausente, de outro tipo ou corrompido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, AutoShapeSettings& out);
    static void Sanitize(AutoShapeSettings& settings) noexcept;
};

} // namespace Draw
