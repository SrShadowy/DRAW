#pragma once

#include <cstdint>
#include <string>

namespace Draw {

// Editor de pincel, bloco 2 — de onde a textura de padrão veio, para reeditar depois. O que o motor
// usa é a máscara (BrushParams::texture, gravada em BrushPreset::texture_path); a receita só refaz.
enum class TextureSource : uint8_t {
    Baked = 0,   // fixa: desenhada à mão ou importada sem receita (o de antes)
    Image,       // imagem em `image_path` com os ajustes abaixo
    Noise,       // ruído suave
    Paper,       // grão de papel (ruído fino + fibras)
    Canvas,      // tela (trama de fios)
    Hatch,       // hachura diagonal
    Dots         // pontilhado
};
inline constexpr uint8_t kMaxTextureSource = static_cast<uint8_t>(TextureSource::Dots);

inline constexpr int kDefaultProceduralSize = 256;
inline constexpr int kMinProceduralDetail = 2;
inline constexpr int kMaxProceduralDetail = 128;
inline constexpr int kDefaultProceduralDetail = 12;

// Os ajustes seguem os do padrão do Krita (PatternAdjust, brush_texture_qt.hpp).
struct TextureRecipe {
    TextureSource source = TextureSource::Baked;
    std::string image_path;
    uint32_t seed = 1;
    int size = kDefaultProceduralSize;      // lado da textura gerada (px)
    int detail = kDefaultProceduralDetail;  // tamanho da célula / fio / linha / ponto (px)
    double scale = 1;
    double brightness = 0;
    double contrast = 1;
    bool invert = false;
    int cutoff_policy = 0;
    int cutoff_left = 0;
    int cutoff_right = 255;

    bool operator==(const TextureRecipe&) const = default;
};

} // namespace Draw
