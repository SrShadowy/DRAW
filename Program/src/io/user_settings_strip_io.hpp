#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

namespace Draw {

// F34e — a ordem da barra da esquerda: ferramentas fixas e atalhos de pincel numa lista só.
// Apêndice no FIM do settings.bin, depois dos favoritos (F34c): um build anterior ignora os bytes
// extras; sem o apêndice, a barra fica na ordem de fábrica com os favoritos no fim.
inline constexpr char kStripChunkMagic[8] = {'D', 'R', 'A', 'W', 'S', 'T', 'R', '1'};
inline constexpr uint32_t kStripChunkVersion = 1;
inline constexpr uint32_t kMaxStripEntries = 64;
inline constexpr uint32_t kMaxStripEntryKeyBytes = 128;

// `is_favorite` falso = ferramenta fixa (a chave é o id estável da categoria); verdadeiro = atalho
// de pincel (a chave é o id do preset).
struct StripEntryData {
    bool is_favorite = false;
    std::string key;

    bool operator==(const StripEntryData&) const = default;
};

struct ToolStripOrderData {
    std::vector<StripEntryData> entries;

    bool operator==(const ToolStripOrderData&) const = default;
};

class UserSettingsStripIO {
public:
    // Nada é escrito com a lista vazia (arquivo idêntico ao de antes da F34e).
    static void Write(std::ostream& out, const ToolStripOrderData& order);
    // Ausente, de outra versão, truncado ou com CRC errado devolve false sem tocar em `out`.
    static bool Read(const uint8_t* data, size_t size, ToolStripOrderData& out);
    // Bytes do apêndice que começa em `data` (0 se não for um apêndice de ordem inteiro).
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
    // Tira chaves vazias/longas demais, entradas repetidas (fica a primeira) e corta no teto.
    static void Sanitize(ToolStripOrderData& order) noexcept;
};

} // namespace Draw
