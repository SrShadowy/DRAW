#pragma once

#include "../core/canvas/canvas.hpp"
#include "../io/user_settings_bucket_io.hpp"
#include "../render/renderer.hpp"
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Draw {

// F23c — pixels que o balde lê para detectar a região. "Camada atual" lê os tiles da camada ativa
// direto; as outras origens compõem cada tile sob demanda pelo compositor (sem papel) e guardam o
// resultado só durante o preenchimento (256 KB por tile tocado).
class BucketDetectionSource {
public:
    BucketDetectionSource(const Canvas& canvas, BucketSource requested);

    // A origem que `requested` vira neste canvas, sem montar a fonte.
    [[nodiscard]] static BucketSource Resolve(const Canvas& canvas, BucketSource requested) noexcept;

    // A origem usada de fato: "referência" sem nenhuma camada marcada cai na camada atual.
    [[nodiscard]] BucketSource Effective() const noexcept { return effective_; }

    // Pixels do tile (tx, ty) na origem; nullptr = tile transparente.
    [[nodiscard]] const Color32* TileData(int32_t tx, int32_t ty);
    [[nodiscard]] Color32 Pixel(int32_t x, int32_t y);

private:
    const Canvas& canvas_;
    BucketSource effective_ = BucketSource::CurrentLayer;
    LayerFilter accept_;
    std::unordered_map<uint64_t, std::vector<Color32>> composed_;   // vazio = tile transparente
    std::vector<TileRef> refs_;
};

} // namespace Draw
