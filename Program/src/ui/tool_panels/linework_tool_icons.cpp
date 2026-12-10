// Ícones Linework: SVGs em tool_icon_svgs.hpp (grade 24×24), rasterizados no tamanho pedido.
#include "linework_tool_icons.hpp"
#include "tool_icon_svgs.hpp"

namespace Draw {

namespace {

const char* SvgForLinework(ToolId id) {
    switch (id) {
    case ToolId::LineworkCurve:
        return ToolSvg::kLwCurve;
    case ToolId::LineworkLine:
        return ToolSvg::kLwLine;
    case ToolId::LineworkEdit:
        return ToolSvg::kLwEdit;
    case ToolId::LineworkPressure:
        return ToolSvg::kLwPressure;
    case ToolId::LineworkWeight:
        return ToolSvg::kLwWeight;
    case ToolId::LineworkColor:
        return ToolSvg::kLwColor;
    case ToolId::LineworkEraser:
        return ToolSvg::kLwEraser;
    case ToolId::LineworkPen:
    default:
        return ToolSvg::kLwPen;
    }
}

} // namespace

QIcon LineworkToolIcon(ToolId id, int size) {
    return ToolSvg::RenderToolSvg(SvgForLinework(id), size);
}

QIcon LineworkCategoryIcon(int size) {
    return ToolSvg::RenderToolSvg(ToolSvg::kLwCurve, size);
}

} // namespace Draw
