#pragma once

#include <QIcon>
#include <QPixmap>
#include <cstdint>
#include <vector>
#include "../tool_panels/tool_palette.hpp"

namespace Draw {

struct BrushPreset;

class BrushIconFactory {
public:
    static QIcon GetIcon(ToolId id, int size = 16);
    static QIcon GetCategoryIcon(ToolCategory cat, int size = 18);
    static QIcon GetPresetIcon(const BrushPreset& preset);
    // F34b: imagem própria do preset (PNG/JPG/SVG crus). Ícone nulo = imagem sem conteúdo.
    static QIcon GetCustomPresetIcon(const std::vector<uint8_t>& image_bytes);
    // O arquivo escolhido no editor pode ser desenhado (raster ou SVG).
    static bool IsPresetImageValid(const std::vector<uint8_t>& image_bytes);
};

} // namespace Draw
