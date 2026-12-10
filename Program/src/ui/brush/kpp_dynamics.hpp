#pragma once

#include "brush_import.hpp"
#include <QHash>
#include <QString>
#include <optional>

namespace Draw {

// SPEC-006 §4 (dinâmicas) — dinâmicas do preset do Krita traduzidas para a variação de carimbo do DRAW (F17).
// Só o que tem equivalente: sensor "fuzzy" (aleatório por carimbo) de tamanho/opacidade/rotação,
// espalhamento, e o motor spray (área, partículas, tamanho e opacidade aleatórios). Pressão, curvas
// e cor HSV ficam de fora. F18: motor "sketchbrush" (ligações) e o ponto de pressão zero das curvas
// de pressão de tamanho e opacidade.
struct KritaDynamics {
    ImportedVariation variation;
    std::optional<double> spacing;   // spray: o espaçamento do Krita é da ÁREA, não da partícula
    ImportedSketch sketch;           // F18: motor "sketchbrush"
    ImportedTexture texture;         // F19: "Texture/Pattern/..." (padrão embutido)
    double size_scale = 1;           // sketch com distanceOpacity: raio efetivo menor (ver .cpp)
    std::optional<double> min_size_ratio;
    std::optional<double> min_density_ratio;
};

// `params`: <param name> -> texto, do XML do preset; `size_px`: tamanho final do pincel no DRAW.
[[nodiscard]] KritaDynamics MapKritaDynamics(const QHash<QString, QString>& params, double size_px);

} // namespace Draw
