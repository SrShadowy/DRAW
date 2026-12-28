#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>

namespace Draw {

// Teto do endereço do servidor. Com o convite na frente ainda cabe em kMaxAddressBytes.
inline constexpr size_t kMaxRoomServerBytes = 110;

// Servidor de salas escolhido pela pessoa: apêndice no FIM do settings.bin (depois do de idioma). O
// leitor antigo ignora bytes extras; arquivo sem o apêndice lê vazio (o servidor padrão do DRAW).
inline constexpr char kRoomServerChunkMagic[8] = {'D', 'R', 'A', 'W', 'R', 'M', 'S', '1'};
inline constexpr uint32_t kRoomServerChunkVersion = 1;

class UserSettingsRoomsIO {
public:
    // Escreve o apêndice (nada, com o servidor padrão).
    static void Write(std::ostream& out, const std::string& server);
    // false = ausente ou corrompido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, std::string& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
