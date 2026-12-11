#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// F37 — preferência de atualização no settings.bin, num apêndice no FIM (depois do da forma
// automática, F26). O leitor antigo ignora bytes extras; arquivo sem o apêndice lê o padrão.
inline constexpr char kUpdateChunkMagic[8] = {'D', 'R', 'A', 'W', 'U', 'P', 'D', '1'};
inline constexpr uint32_t kUpdateChunkVersion = 1;
inline constexpr uint8_t kDefaultCheckUpdatesOnStartup = 1;

struct UpdateSettings {
    // Consulta a última release do GitHub ao abrir o programa (só avisa; não baixa nada).
    bool check_on_startup = (kDefaultCheckUpdatesOnStartup != 0);

    bool operator==(const UpdateSettings&) const = default;
};

class UserSettingsUpdateIO {
public:
    // Escreve o apêndice (nada, se for o padrão).
    static void Write(std::ostream& out, const UpdateSettings& settings);
    // false = ausente, de outro tipo ou corrompido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, UpdateSettings& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
