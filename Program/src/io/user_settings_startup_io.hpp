#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// O que abrir ao iniciar o programa. Os valores vão para o disco: não renumerar.
enum class StartupOpenMode : uint8_t {
    Nothing = 0,          // só a janela, sem documento
    NewCanvasDialog = 1,  // pergunta o tamanho (Novo Canvas)
    DefaultCanvas = 2,    // um canvas em branco no tamanho padrão (como sempre foi)
    LastWork = 3          // o arquivo mais recente de "Abrir recente"
};
inline constexpr uint8_t kStartupOpenModeCount = 4;
inline constexpr StartupOpenMode kDefaultStartupOpenMode = StartupOpenMode::DefaultCanvas;

struct StartupSettings {
    StartupOpenMode open = kDefaultStartupOpenMode;

    bool operator==(const StartupSettings&) const = default;
};

// Apêndice no FIM do settings.bin (depois do servidor das salas). O leitor antigo ignora bytes
// extras; arquivo sem o apêndice lê o canvas padrão.
inline constexpr char kStartupChunkMagic[8] = {'D', 'R', 'A', 'W', 'S', 'T', 'R', 'T'};
inline constexpr uint32_t kStartupChunkVersion = 1;

class UserSettingsStartupIO {
public:
    // Escreve o apêndice (nada, com o canvas padrão).
    static void Write(std::ostream& out, const StartupSettings& settings);
    // false = ausente, corrompido ou valor desconhecido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, StartupSettings& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
