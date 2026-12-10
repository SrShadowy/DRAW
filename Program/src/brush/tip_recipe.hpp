#pragma once

#include <cstdint>

namespace Draw {

// Editor de pincel, bloco 3 — ponta gerada por código (como o "auto brush" do Krita, em desenho
// nosso). O motor usa a máscara (BrushParams::custom_tip/tip_frames, gravada em tip_image_path);
// a receita só refaz e reabre no editor.
enum class TipSource : uint8_t {
    Baked = 0,    // fixa: desenhada à mão, importada ou redonda padrão (o de antes)
    Procedural
};
enum class TipShape : uint8_t {
    Circle = 0,
    Rectangle
};
inline constexpr uint8_t kMaxTipShape = static_cast<uint8_t>(TipShape::Rectangle);

inline constexpr int kDefaultTipRecipeSize = 128;
inline constexpr int kMinTipSpikes = 2;     // 2 = a forma inteira (sem pétalas)
inline constexpr int kMaxTipSpikes = 24;
inline constexpr int kMaxTipRecipeFrames = 16;

struct TipRecipe {
    TipSource source = TipSource::Baked;
    TipShape shape = TipShape::Circle;
    int size = kDefaultTipRecipeSize;   // lado da máscara (px)
    double ratio = 1;                   // altura / largura da forma (0, 1]
    double hardness_h = 1;              // dureza da borda na horizontal [0, 1]
    double hardness_v = 1;              // e na vertical
    int spikes = kMinTipSpikes;         // pétalas: a forma repetida em volta do centro
    double randomness = 0;              // tira tinta ao acaso em cada pixel [0, 1]
    double density = 1;                 // fração de pixels que ficam [0, 1] (pontilhado)
    uint32_t seed = 1;
    int frames = 1;                     // quadros com sementes seguidas (variação por carimbo)

    bool operator==(const TipRecipe&) const = default;
};

} // namespace Draw
