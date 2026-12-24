#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// Preferências de exibição no settings.bin, num apêndice no FIM (depois do da ordem da barra,
// F34e). O leitor antigo ignora bytes extras; arquivo sem o apêndice lê o padrão.
inline constexpr char kDisplayChunkMagic[8] = {'D', 'R', 'A', 'W', 'D', 'S', 'P', '1'};
inline constexpr uint32_t kDisplayChunkVersion = 1;
inline constexpr uint8_t kDefaultGpuView = 0;
inline constexpr uint8_t kDefaultGpuStamp = 0;

struct DisplaySettings {
    // BETA: a placa de vídeo desenha a vista do canvas direto na janela (lida antes de o programa
    // abrir; ligada no meio da sessão, só ajuda abaixo de 100% ou girada). O documento não
    // muda: os pixels gravados, o histórico e a sala continuam vindo do motor.
    bool gpu_view = (kDefaultGpuView != 0);
    // BETA: a placa de vídeo faz o carimbo do dedo com mistura (o Óleo Real e parentes). O pixel
    // gravado muda um pouco em relação ao do processador (ver brush/dab_accelerator.hpp).
    bool gpu_stamp = (kDefaultGpuStamp != 0);
    // F25: mostrar em vermelho no canvas o que a máscara esconde, enquanto se pinta nela.
    bool mask_tint = true;
    // F40c: prévia do pincel embaixo da paleta.
    bool brush_preview = true;

    bool operator==(const DisplaySettings&) const = default;
};

class UserSettingsDisplayIO {
public:
    // Escreve o apêndice (nada, se for o padrão).
    static void Write(std::ostream& out, const DisplaySettings& settings);
    // false = ausente, de outro tipo ou corrompido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, DisplaySettings& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
