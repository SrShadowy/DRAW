#pragma once

#include <QIcon>
#include <QPixmap>
#include "../tool_panels/tool_palette.hpp"

namespace Draw {

struct BrushPreset;

class BrushIconFactory {
public:
    static QIcon GetIcon(ToolId id, int size = 16);
    static QIcon GetCategoryIcon(ToolCategory cat, int size = 18);
    static QIcon GetPresetIcon(const BrushPreset& preset);
};

} // namespace Draw
