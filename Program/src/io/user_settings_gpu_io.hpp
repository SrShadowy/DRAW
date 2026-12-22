#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>

namespace Draw {

// Placa de vídeo escolhida para o trabalho de GPU, no settings.bin, num apêndice no FIM (depois do
// de exibição). O leitor antigo ignora bytes extras; arquivo sem o apêndice lê "automática".
inline constexpr char kGpuDeviceChunkMagic[8] = {'D', 'R', 'A', 'W', 'G', 'P', 'U', '1'};
inline constexpr uint32_t kGpuDeviceChunkVersion = 1;
// Tamanho fixo do identificador no arquivo, com o zero do fim ("pci-0000_03_00_0" tem 16 letras).
inline constexpr size_t kGpuDeviceIdBytes = 64;

struct GpuDeviceSettings {
    // Identificador da placa (ver ui/gpu/gpu_devices.hpp); vazio = automática, a que o sistema der.
    std::string device_id;

    bool operator==(const GpuDeviceSettings&) const = default;
};

class UserSettingsGpuIO {
public:
    // Escreve o apêndice (nada, se for o padrão). Identificador maior que o campo é cortado.
    static void Write(std::ostream& out, const GpuDeviceSettings& settings);
    // false = ausente, de outro tipo ou corrompido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, GpuDeviceSettings& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
