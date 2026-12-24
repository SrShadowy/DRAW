#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// Idioma da interface. Os valores vão para o disco: não renumerar.
enum class UiLanguage : uint8_t {
    Unset = 0,         // a pessoa ainda não escolheu
    PortugueseBrazil,  // a língua dos textos no código
    English
};
inline constexpr uint8_t kUiLanguageCount = 3;

// Apêndice no FIM do settings.bin (depois do de degradês, F55). O leitor antigo ignora bytes extras;
// arquivo sem o apêndice lê Unset.
inline constexpr char kLanguageChunkMagic[8] = {'D', 'R', 'A', 'W', 'L', 'N', 'G', '1'};
inline constexpr uint32_t kLanguageChunkVersion = 1;

class UserSettingsLanguageIO {
public:
    // Escreve o apêndice (nada, sem escolha).
    static void Write(std::ostream& out, UiLanguage language);
    // false = ausente, corrompido ou idioma desconhecido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, UiLanguage& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
