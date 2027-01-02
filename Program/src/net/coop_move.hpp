#pragma once

// Mover na sala (protocolo 18): a camada ou a máscara inteira anda por comando, sem pixels no fio. Cada
// participante desloca o conteúdo oficial que já tem, com esta mesma conta. C++ puro, sem Qt.

#include "../core/tiles/sparse_grid.hpp"

#include <cstdint>
#include <utility>
#include <vector>

namespace Draw::Coop {

// Limite de um deslocamento no fio: folga sobre a maior folha, sem estourar a conta dos ladrilhos.
inline constexpr int32_t kMaxMoveOffsetPx = 1 << 24;

struct PlaneMove {
    int32_t dx = 0;
    int32_t dy = 0;
    [[nodiscard]] bool Any() const noexcept { return dx != 0 || dy != 0; }
    [[nodiscard]] PlaneMove Reversed() const noexcept { return {-dx, -dy}; }
    [[nodiscard]] bool Fits() const noexcept {
        return dx >= -kMaxMoveOffsetPx && dx <= kMaxMoveOffsetPx && dy >= -kMaxMoveOffsetPx && dy <= kMaxMoveOffsetPx;
    }
};

// O gesto visto de quem move: cada plano (coop_plane.hpp) antes de andar, com os ladrilhos divididos, e o
// último número da sala naquela hora (CoopSession::EditStamp).
struct MoveBase {
    std::vector<std::pair<int, SparseGrid>> planes;
    uint64_t stamp = 0;
};

// O que aconteceu com o gesto: os planos de `as_tiles` não puderam ir por comando e precisam dos pixels.
struct MoveSent {
    bool any = false;
    std::vector<int32_t> as_tiles;
};

struct ShiftResult {
    std::vector<std::pair<int32_t, int32_t>> changed;   // com conteúdo antes ou depois, dentro da folha
    bool lossless = true;   // nada saiu da folha: o deslocamento contrário devolve tudo
};

// `after` = `before` já deslocado: tira os ladrilhos que ficaram fora da folha (como nas outras edições
// da sala) e diz quais mudaram. `cols` e `rows`: ladrilhos da folha.
[[nodiscard]] ShiftResult ClipShifted(const SparseGrid& before, SparseGrid& after, int32_t cols, int32_t rows);

// CRC de cada ladrilho de `tiles` em `grid` (0 = vazio), e o de todos juntos: é por ele que quem só
// recebeu o deslocamento sabe se chegou ao mesmo resultado do anfitrião.
struct ShiftCrc {
    std::vector<uint32_t> tiles;
    uint32_t whole = 0;
};
[[nodiscard]] ShiftCrc CrcOfShift(const SparseGrid& grid, const std::vector<std::pair<int32_t, int32_t>>& tiles);

} // namespace Draw::Coop
