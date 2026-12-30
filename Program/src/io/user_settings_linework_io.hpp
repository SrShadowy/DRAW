#pragma once

#include "../core/linework/linework_editing.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// Apêndice da borracha de Linework no FIM do settings.bin (depois do da tela inicial). O leitor antigo
// ignora bytes extras; no padrão, nada é gravado.
inline constexpr char kLineworkEraserChunkMagic[8] = {'D', 'R', 'A', 'W', 'L', 'W', 'E', '1'};
inline constexpr uint32_t kLineworkEraserChunkVersion = 1;

class UserSettingsLineworkIO {
public:
    static void Write(std::ostream& out, const LineworkEraserSettings& settings);
    // false = ausente, corrompido ou modo desconhecido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, LineworkEraserSettings& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
    static void Sanitize(LineworkEraserSettings& settings) noexcept;
};

} // namespace Draw
