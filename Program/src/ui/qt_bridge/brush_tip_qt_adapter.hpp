#pragma once

#include "../../brush/brush_tip.hpp"
#include <QImage>
#include <memory>
#include <string>

namespace Draw {

// Conversões Qt opcionais para visualização e importação de pontas BrushTip (fronteira UI).
[[nodiscard]] QImage BrushTipToQImage(const BrushTip& tip);
[[nodiscard]] std::shared_ptr<BrushTip> BrushTipFromQImage(
    const QImage& image,
    const std::string& name = "",
    int max_dimension = kDefaultMaxTipDimension);
[[nodiscard]] std::shared_ptr<BrushTip> BrushTipFromImageFile(
    const std::string& file_path,
    int max_dimension = kDefaultMaxTipDimension);

} // namespace Draw
