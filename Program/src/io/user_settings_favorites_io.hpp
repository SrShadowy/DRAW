#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

namespace Draw {

// F34c — favoritos da barra de ferramentas da esquerda: ids estáveis de pincel, na ordem dos
// atalhos. Apêndice no FIM do settings.bin, depois da exportação (F42): um build anterior ignora
// os bytes extras; sem o apêndice, a lista é vazia.
inline constexpr char kFavoritesChunkMagic[8] = {'D', 'R', 'A', 'W', 'F', 'A', 'V', '1'};
inline constexpr uint32_t kFavoritesChunkVersion = 1;
inline constexpr uint32_t kMaxFavoritePresets = 32;
inline constexpr uint32_t kMaxFavoriteIdBytes = 128;

struct FavoritePresetsData {
    std::vector<std::string> preset_ids;   // ids (ou nome, quando o preset não tem id)

    bool operator==(const FavoritePresetsData&) const = default;
};

class UserSettingsFavoritesIO {
public:
    // Nada é escrito com a lista vazia (arquivo idêntico ao de antes da F34c).
    static void Write(std::ostream& out, const FavoritePresetsData& favorites);
    // Ausente, de outra versão, truncado ou com CRC errado devolve false sem tocar em `out`.
    static bool Read(const uint8_t* data, size_t size, FavoritePresetsData& out);
    // Bytes do apêndice que começa em `data` (0 se não for um apêndice de favoritos inteiro).
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
    // Tira vazios, longos demais e repetidos (fica o primeiro) e corta no teto. Idempotente.
    static void Sanitize(FavoritePresetsData& favorites) noexcept;
};

} // namespace Draw
