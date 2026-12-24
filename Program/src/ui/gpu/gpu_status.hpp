#pragma once

#include "../common/ui_text.hpp"

#include <QString>
#include <cstdint>

namespace Draw::Gpu {

enum class Backend { Cpu, OpenGl };

// As duas frentes da F64 que escolhem entre o processador e a placa.
enum class Front { View, Stamp };

// Variáveis de ambiente que forçam cada frente ligada (qualquer inteiro diferente de zero), sem
// tocar nas preferências: é como os testes rodam o mesmo cenário nos dois modos.
inline constexpr const char* kViewEnvironmentVariable = "DRAW_GPU_VIEW";
inline constexpr const char* kStampEnvironmentVariable = "DRAW_GPU_STAMP";

// Constantes comuns às frentes da placa (vista, carimbo e camada residente).
inline constexpr uint8_t kOpaqueAlpha = 255;
inline constexpr int kBytesPerPixel = 4;
inline constexpr float kChannelMax = 255;

// Quem está desenhando cada frente agora e por quê, mais o que a placa movimentou desde que o
// programa abriu. É o que o HUD e o log mostram: sem isto a volta ao processador era silenciosa.
struct Status {
    Backend view = Backend::Cpu;
    Backend stamp = Backend::Cpu;
    QString view_reason = UiText::tr("desligada");
    QString stamp_reason = UiText::tr("desligado");
    uint64_t view_tiles_uploaded = 0;    // ladrilhos compostos enviados para a vista
    uint64_t stamp_tiles_uploaded = 0;   // ladrilhos da camada enviados para o carimbo
    uint64_t readback_bytes = 0;         // bytes trazidos de volta da placa (vista + carimbo)
    uint64_t view_texture_bytes = 0;     // memória de vídeo que a vista segura agora
    uint64_t stamp_texture_bytes = 0;    // idem, o carimbo (camada, caixa e patch)
};

// Um lugar só para as duas preferências, as duas variáveis de ambiente e o estado das frentes.
// Pode ser chamado de qualquer thread (o carimbo recusa o traço de fora da thread da interface e
// registra o motivo de lá).
class Settings {
public:
    // As duas preferências do usuário de uma vez (ao abrir e ao confirmar as Preferências).
    static void Configure(bool view_enabled, bool stamp_enabled);
    static void SetViewEnabled(bool enabled);
    static void SetStampEnabled(bool enabled);
    // Ligada pela preferência ou pela variável de ambiente.
    [[nodiscard]] static bool ViewEnabled() noexcept;
    [[nodiscard]] static bool StampEnabled() noexcept;

    [[nodiscard]] static Status CurrentStatus();
    // Registra quem ficou com a frente e por quê. Só escreve no log quando a decisão muda.
    static void SetViewStatus(Backend backend, const QString& reason);
    static void SetStampStatus(Backend backend, const QString& reason);

    // O que a placa movimentou: ladrilhos enviados, bytes lidos de volta e a memória de vídeo que
    // a frente segura agora (o valor inteiro, não a diferença).
    static void CountUploadedTiles(Front front, uint64_t tiles) noexcept;
    static void CountReadback(uint64_t bytes) noexcept;
    static void SetTextureBytes(Front front, uint64_t bytes) noexcept;
    [[nodiscard]] static uint64_t TextureBytes(Front front) noexcept;
    // Soma das duas frentes: é contra isto que o teto único de memória de vídeo é conferido.
    [[nodiscard]] static uint64_t TextureBytesInUse() noexcept;
    // O maior total que as duas frentes já seguraram ao mesmo tempo nesta sessão (para o teto de
    // memória: o driver demora a devolver a memória das texturas soltas).
    [[nodiscard]] static uint64_t MostTextureBytesHeld() noexcept;
};

} // namespace Draw::Gpu
