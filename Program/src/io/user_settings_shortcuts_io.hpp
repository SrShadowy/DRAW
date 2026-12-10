#pragma once

#include "user_settings_io.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <vector>

namespace Draw {

// F12 — apendice de atalhos no FIM do settings.bin v1.
//
// O leitor v1 ignora bytes extras depois do payload (mesma tecnica do apendice DRAW_LINEWORK_1 do
// .draw): um build sem F12 abre o arquivo novo normalmente, e um arquivo sem apendice (todo
// settings.bin anterior a F12) abre aqui sem atalhos personalizados. O apendice tem magic, versao
// e CRC proprios: corrompido, so os atalhos voltam ao padrao — as demais preferencias ficam.
// Nenhuma personalizacao = nenhum apendice (o arquivo fica byte a byte igual ao v1).
inline constexpr char kShortcutChunkMagic[8] = {'D', 'R', 'A', 'W', 'K', 'E', 'Y', '1'};
inline constexpr uint32_t kShortcutChunkVersion = 1;

class UserSettingsShortcutsIO {
public:
    // Escreve o apendice (nada, se `records` estiver vazio). Os registros ja vem sanitizados.
    static void Write(std::ostream& out, const std::vector<ShortcutOverrideRecord>& records);
    // Le o apendice que comeca em `data`. Ausente, de outra versao ou corrompido devolve false
    // sem tocar em `out`.
    static bool Read(const uint8_t* data, size_t size, std::vector<ShortcutOverrideRecord>& out);
    // Bytes ocupados pelo apendice que comeca em `data` (0 se ausente ou com tamanho impossivel),
    // para achar o apendice seguinte mesmo se este estiver corrompido por dentro.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
