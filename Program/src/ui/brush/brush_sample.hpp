#pragma once

#include "../../brush/brush_params.hpp"
#include <QColor>
#include <QPixmap>
#include <QSize>

namespace Draw {

// O traço do pincel numa cor só e sem fundo, para mostrar num botão: desenhado pelo motor de verdade.
// Borracha, borrão e desfoque aparecem pela forma da ponta, já que sozinhos não deixam tinta.
[[nodiscard]] QPixmap BrushSample(const BrushParams& params, const QSize& size, const QColor& ink, qreal pixel_ratio);

// Um toque só, com `diameter` pixels, sempre com a tinta cheia: serve para reconhecer a ponta, não a
// força do pincel. Vazio quando o pincel não deixa marca num toque.
[[nodiscard]] QPixmap BrushTipSample(const BrushParams& params, double diameter, const QColor& ink, qreal pixel_ratio);

} // namespace Draw
