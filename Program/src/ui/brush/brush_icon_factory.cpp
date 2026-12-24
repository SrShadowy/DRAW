#include "brush_icon_factory.hpp"
#include "../tool_panels/linework_tool_icons.hpp"
#include "../tool_panels/tool_icon_svgs.hpp"

namespace Draw {

namespace {

const char* SvgForTool(ToolId id) {
    switch (id) {
    case ToolId::Pen:
        return ToolSvg::kPenNib;
    case ToolId::Airbrush:
        return ToolSvg::kAirbrush;
    case ToolId::Brush:
        return ToolSvg::kBrush;
    case ToolId::Water:
        return ToolSvg::kWater;
    case ToolId::Marker:
        return ToolSvg::kMarker;
    case ToolId::Eraser:
        return ToolSvg::kEraser;
    case ToolId::Blur:
    case ToolId::Smudge:
        return ToolSvg::kBlend;
    case ToolId::Bucket:
        return ToolSvg::kBucket;
    case ToolId::Gradient:
        return ToolSvg::kGradient;
    case ToolId::Crop:
        return ToolSvg::kCrop;
    case ToolId::Eyedropper:
        return ToolSvg::kEyedropper;
    case ToolId::SelectRect:
        return ToolSvg::kSelectRect;
    case ToolId::SelectLasso:
        return ToolSvg::kSelectLasso;
    case ToolId::SelectWand:
        return ToolSvg::kWand;
    case ToolId::SelectPen:
        return ToolSvg::kSelectPen;
    case ToolId::SelectEraser:
        return ToolSvg::kSelectEraser;
    case ToolId::Move:
        return ToolSvg::kMove;
    case ToolId::Hand:
        return ToolSvg::kHand;
    case ToolId::Zoom:
        return ToolSvg::kZoom;
    case ToolId::Rotate:
        return ToolSvg::kRotate;
    case ToolId::Ruler:
        return ToolSvg::kRuler;
    case ToolId::Liquify:
        return ToolSvg::kLiquify;
    case ToolId::Shape:
        return ToolSvg::kShape;
    case ToolId::BinaryPen:
    default:
        return ToolSvg::kPencil;
    }
}

const char* SvgForCategory(ToolCategory cat) {
    switch (cat) {
    case ToolCategory::Navigation:
        return ToolSvg::kHand;
    case ToolCategory::Move:
        return ToolSvg::kMove;
    case ToolCategory::Selection:
        return ToolSvg::kSelectRect;
    case ToolCategory::Eyedropper:
        return ToolSvg::kEyedropper;
    case ToolCategory::Pen:
        return ToolSvg::kPenNib;
    case ToolCategory::Pencil:
        return ToolSvg::kPencil;
    case ToolCategory::Airbrush:
        return ToolSvg::kAirbrush;
    case ToolCategory::Blend:
        return ToolSvg::kBlend;
    case ToolCategory::Eraser:
        return ToolSvg::kEraser;
    case ToolCategory::Fill:
        return ToolSvg::kBucket;
    case ToolCategory::Guide:
        return ToolSvg::kRuler;
    case ToolCategory::Deform:
        return ToolSvg::kLiquify;
    case ToolCategory::Shape:
        return ToolSvg::kShape;
    case ToolCategory::Brush:
    case ToolCategory::All:
    default:
        return ToolSvg::kBrush;
    }
}

} // namespace

QIcon BrushIconFactory::GetIcon(ToolId id, int size) {
    if (IsLineworkTool(id)) {
        return LineworkToolIcon(id, size);
    }
    return ToolSvg::RenderToolSvg(SvgForTool(id), size);
}

QIcon BrushIconFactory::GetCategoryIcon(ToolCategory cat, int size) {
    if (cat == ToolCategory::Linework) {
        return LineworkCategoryIcon(size);
    }
    return ToolSvg::RenderToolSvg(SvgForCategory(cat), size);
}

} // namespace Draw
