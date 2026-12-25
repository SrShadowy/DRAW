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
    Smooth,     // suaviza o campo (tira ondulação sem desfazer a deformação)
    Crystals,   // parte o desenho em cacos que saem do centro, cada um a seu tanto
    Edge        // puxa os dois lados para a linha do movimento (encolhe para uma linha, não um ponto)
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
// Cristais: quanto um caco anda por carimbo com força cheia, em fração da distância ao centro (para
// fora) e do raio (para o lado de cada um); e o tamanho do caco, em fração do raio e no mínimo em px.
inline constexpr double kLiquifyCrystalPushPerStamp = 0.1;
inline constexpr double kLiquifyCrystalLeanPerStamp = 0.02;
inline constexpr double kLiquifyCrystalShard = 0.2;
inline constexpr double kLiquifyCrystalMinShardPx = 12;
// Distorção: o período da ondulação, em fração do raio, e o mínimo em px.
inline constexpr double kLiquifyDistortionPeriod = 0.3;
inline constexpr double kLiquifyDistortionMinPeriodPx = 12;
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
    double distortion = 0;                        // 0 a 1: irregularidade somada ao efeito
    double momentum = 0;                          // 0 a 1: quanto o gesto segue depois de soltar

    [[nodiscard]] double Radius() const noexcept;   // já preso aos limites
};

// O modo deforma o desenho (Restaurar e Suavizar só mexem no que já foi deformado: distorção e
// inércia não valem para eles).
[[nodiscard]] constexpr bool LiquifyModeWarps(LiquifyMode mode) noexcept {
    return mode != LiquifyMode::Restore && mode != LiquifyMode::Smooth;
}

// A menor área que contém as duas (vazia não conta).
[[nodiscard]] RectI LiquifyUnite(const RectI& a, const RectI& b) noexcept;

// Um carimbo no campo, centrado em `center` (px de canvas). `motion` é quanto o ponteiro andou
// neste passo (Empurrar) ou a direção da linha, de qualquer comprimento (Borda; zero = ainda não há
// linha, não age); os outros modos não usam. `pressure` de 0 a 1. Devolve a área de canvas cujos pixels
// dependem dos nós mexidos (vazia = o campo não mudou).
RectI StampLiquify(LiquifyField& field, const LiquifyBrush& brush, Vec2 center, Vec2 motion,
                   double pressure);

// O trecho de `from` até `to` em carimbos espaçados por kLiquifySpacing do raio. Devolve a união
// das áreas. Sem distância, não carimba. `line` é a direção da linha da Borda.
RectI StampLiquifySegment(LiquifyField& field, const LiquifyBrush& brush, Vec2 from, Vec2 to,
                          double pressure, Vec2 line = Vec2());

} // namespace Draw
