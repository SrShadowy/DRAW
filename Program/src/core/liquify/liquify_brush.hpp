#pragma once

#include "liquify_field.hpp"
#include <cstdint>

namespace Draw {

// F22 — o pincel do liquify: cada carimbo altera o campo de deslocamento debaixo dele. Só contas
// básicas e raiz (nada de seno/cosseno da biblioteca), para o mesmo gesto dar o mesmo campo no
// Linux e no Windows.
enum class LiquifyMode : uint8_t {
    Push = 0,   // empurra o desenho na direção do movimento
    TwirlCW,    // gira no sentido horário
    TwirlCCW,   // gira no sentido anti-horário
    Pinch,      // encolhe em direção ao centro
    Bloat,      // infla a partir do centro
    Restore,    // devolve o campo a zero (o desenho volta ao original)
    Smooth      // suaviza o campo (tira ondulação sem desfazer a deformação)
};

inline constexpr double kLiquifyMinSizePx = 8;       // duas células do campo
inline constexpr double kLiquifyMaxSizePx = 2000;
inline constexpr double kLiquifyDefaultSizePx = 120;
inline constexpr double kLiquifyDefaultStrength = 0.5;
inline constexpr double kLiquifyDefaultHardness = 0;
// Distância entre carimbos ao arrastar, em fração do raio, e o mínimo em px.
inline constexpr double kLiquifySpacing = 0.25;
inline constexpr double kLiquifyMinStepPx = 1;
// Um movimento sozinho não gera mais carimbos que isto (ponteiro que saltou a tela inteira).
inline constexpr int kLiquifyMaxStampsPerMove = 512;
// Girar: ângulo por carimbo com força cheia, em radianos.
inline constexpr double kLiquifyTwirlPerStamp = 0.08;
// Encolher e inflar: fração da distância ao centro por carimbo com força cheia.
inline constexpr double kLiquifyScalePerStamp = 0.06;
// Restaurar: deslocamento menor que isto vira zero exato (o pixel volta a ser o original).
inline constexpr double kLiquifyRestoreSnapPx = 0.05;
// Teto do deslocamento de um nó, em px (limita de quão longe um ladrilho busca pixels).
inline constexpr double kLiquifyMaxDisplacementPx = 4096;

struct LiquifyBrush {
    LiquifyMode mode = LiquifyMode::Push;
    double size_px = kLiquifyDefaultSizePx;       // diâmetro
    double strength = kLiquifyDefaultStrength;    // 0 a 1
    double hardness = kLiquifyDefaultHardness;    // 0 a 1: fração do raio com força cheia
    bool pressure_strength = true;                // a pressão da caneta multiplica a força

    [[nodiscard]] double Radius() const noexcept;   // já preso aos limites
};

// A menor área que contém as duas (vazia não conta).
[[nodiscard]] RectI LiquifyUnite(const RectI& a, const RectI& b) noexcept;

// Um carimbo no campo, centrado em `center` (px de canvas). `motion` é quanto o ponteiro andou
// neste passo (só Empurrar usa). `pressure` de 0 a 1. Devolve a área de canvas cujos pixels
// dependem dos nós mexidos (vazia = o campo não mudou).
RectI StampLiquify(LiquifyField& field, const LiquifyBrush& brush, Vec2 center, Vec2 motion,
                   double pressure);

// O trecho de `from` até `to` em carimbos espaçados por kLiquifySpacing do raio. Devolve a união
// das áreas. Sem distância, não carimba.
RectI StampLiquifySegment(LiquifyField& field, const LiquifyBrush& brush, Vec2 from, Vec2 to,
                          double pressure);

} // namespace Draw
