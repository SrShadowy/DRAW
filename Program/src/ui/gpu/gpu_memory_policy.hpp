#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

// Política única da memória de vídeo do DRAW: teto, reserva, tempo de ociosidade e o que a vista
// guarda para depois. Antes estes números estavam espalhados pelo contexto, pela vista e pelo
// carimbo; quem precisa de um limite vem aqui.
namespace Draw::Gpu {

inline constexpr uint64_t kBytesPerKilobyte = 1024;
inline constexpr uint64_t kBytesPerMegabyte = uint64_t{1} << 20;
// Reserva para o driver e para o sistema: o DRAW usa até 3/4 da memória dedicada lida da placa.
inline constexpr uint64_t kBudgetReserveNumerator = 3;
inline constexpr uint64_t kBudgetReserveDenominator = 4;
// Sem extensão que informe a memória da placa, o teto conservador de uma sessão.
inline constexpr uint64_t kDefaultMemoryBudgetBytes = uint64_t{1536} << 20;
// Sem pintar por este tempo, o carimbo devolve o que guardava para o traço seguinte. Guardar poupa
// preparar a camada de novo (medido: ~30–40 ms no começo do traço numa folha 9999×9999), então a
// devolução não é imediata; mas quem parou de pintar não deve segurar a placa.
inline constexpr int kIdleReleaseMs = 5000;
// Vista: textura sem uso por este tanto de quadros volta para a reserva; a reserva tem este teto.
inline constexpr uint64_t kTileStaleFrames = 120;
inline constexpr std::size_t kMaxSpareTileTextures = 64;
// Os níveis reduzidos somam um terço ao tamanho da textura.
inline constexpr uint64_t kMipBytesNumerator = 4;
inline constexpr uint64_t kMipBytesDenominator = 3;

// O teto de memória de vídeo do DRAW, em bytes. `total` é a memória dedicada da placa (0 = o driver
// não informa: vale um teto fixo conservador). `free_now` é o que a placa tem livre neste momento,
// quando o driver informa, e `held` o que o próprio DRAW segura nela. O teto é o menor entre:
//   - 3/4 do total (a reserva do sistema e do driver);
//   - o que o DRAW segura mais o que está livre agora (outros programas também usam a placa: uma
//     máquina virtual ou um jogo aberto podem ter levado metade dela).
// `held` é o MAIOR valor que o DRAW já segurou, não o de agora: o driver guarda por um tempo a
// memória das texturas soltas para reaproveitar, e nesse intervalo ela não aparece como livre nem
// é mais contada pelo DRAW. Com o valor de agora, o traço seguinte a um traço grande era recusado
// numa placa pequena (medido na Radeon 610M, docs/GPU.md, "Teto e memória livre").
[[nodiscard]] inline uint64_t MemoryBudget(uint64_t total, std::optional<uint64_t> free_now,
                                          uint64_t held) noexcept {
    if (total == 0) {
        return kDefaultMemoryBudgetBytes;
    }
    const uint64_t of_total = total / kBudgetReserveDenominator * kBudgetReserveNumerator;
    return free_now ? std::min(of_total, held + *free_now) : of_total;
}

} // namespace Draw::Gpu
