#pragma once

#include "../core/base/types.hpp"
#include "../core/tiles/tile.hpp"
#include <unordered_map>
#include <list>
#include <vector>
#include <cstdint>
#include <mutex>

namespace Draw {

inline constexpr uint64_t MakeTileKey(int32_t tx, int32_t ty) noexcept {
    return (static_cast<uint64_t>(static_cast<uint32_t>(tx)) << 32) |
            static_cast<uint64_t>(static_cast<uint32_t>(ty));
}

// Entrada no Cache de Projeção (camadas abaixo da ativa)
struct ProjectionEntry {
    uint64_t key = 0;
    int up_to_layer_id = -1;
    uint64_t stack_version = 0;
    std::vector<Color32> pixels; // 256x256 pixels pré-compostos
};

// Cache LRU de Projeção por Tile (Invariante I5/ROADMAP F3)
// Permite que mutações na camada ativa ou superiores reutilizem a projeção inferior.
class TileProjectionCache {
public:
    explicit TileProjectionCache(size_t max_bytes = 128 * 1024 * 1024) noexcept;
    ~TileProjectionCache() noexcept = default;

    // Busca entrada válida de projeção para o tile (tx, ty) até a camada up_to_layer_id
    [[nodiscard]] const Color32* GetProjection(int32_t tx, int32_t ty, int up_to_layer_id, uint64_t stack_version);

    // Armazena ou atualiza a projeção pré-composta de camadas inferiores
    void StoreProjection(int32_t tx, int32_t ty, int up_to_layer_id, uint64_t stack_version, const Color32* data);

    // Invalidação por tile
    void InvalidateTile(int32_t tx, int32_t ty) noexcept;

    // Invalidação total (ex.: reordenação ou exclusão de camada)
    void InvalidateAll() noexcept;

    [[nodiscard]] size_t CurrentMemoryBytes() const noexcept { return current_bytes_; }
    [[nodiscard]] size_t MaxMemoryBytes() const noexcept { return max_bytes_; }
    void SetMaxMemoryBytes(size_t max_bytes) noexcept { max_bytes_ = max_bytes; }

    // Contadores de diagnóstico: quantas projeções foram reaproveitadas e quantas
    // precisaram ser recalculadas. Um acerto evita recompor todas as camadas
    // abaixo da ativa; sem isso não há como saber se o cache paga o próprio custo.
    struct Stats {
        uint64_t hits = 0;
        uint64_t misses = 0;
        uint64_t stores = 0;
    };
    [[nodiscard]] const Stats& GetStats() const noexcept { return stats_; }
    void ResetStats() noexcept { stats_ = Stats{}; }

private:
    size_t max_bytes_ = 128 * 1024 * 1024;
    size_t current_bytes_ = 0;
    Stats stats_;

    std::list<ProjectionEntry> lru_list_;
    std::unordered_map<uint64_t, std::list<ProjectionEntry>::iterator> index_;

    void EvictUntilWithinBudget();
};

// Um cache de projeção com a trava de quem o usa na composição paralela. O compositor tem vários
// (um por trabalhador) e o ladrilho escolhe o seu pela posição, não por quem o compõe: assim o
// mesmo ladrilho acha a própria projeção seja qual for o trabalhador que o pegou. Toda leitura ou
// gravação de `cache` durante a composição acontece com `mutex` travado; a base em si é composta
// fora da trava.
struct LockedProjectionCache {
    explicit LockedProjectionCache(size_t max_bytes) noexcept : cache(max_bytes) {}

    std::mutex mutex;
    TileProjectionCache cache;
};

} // namespace Draw
