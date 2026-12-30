#include "sheet_guides.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace Draw {

namespace {

constexpr double kMmPerInch = 25.4;
constexpr double kMmPerCm = 10;

SheetMargins TurnMargins(const SheetMargins& m, CanvasOrientation op) {
    SheetMargins out = m;
    switch (op) {
        case CanvasOrientation::RotateCw:
            out.right = m.top;
            out.bottom = m.right;
            out.left = m.bottom;
            out.top = m.left;
            break;
        case CanvasOrientation::RotateCcw:
            out.left = m.top;
            out.bottom = m.left;
            out.right = m.bottom;
            out.top = m.right;
            break;
        case CanvasOrientation::Rotate180:
            std::swap(out.top, out.bottom);
            std::swap(out.left, out.right);
            break;
        case CanvasOrientation::FlipHorizontal:
            std::swap(out.left, out.right);
            break;
        case CanvasOrientation::FlipVertical:
            std::swap(out.top, out.bottom);
            break;
    }
    return out;
}

void MirrorLines(std::vector<double>& lines, double size) {
    for (double& at : lines) {
        at = size - at;
    }
}

void TurnGuides(SheetGuides& guides, CanvasOrientation op, double width, double height) {
    guides.margins = TurnMargins(guides.margins, op);
    // Antes de trocar os eixos: qual deles o giro inverte.
    const bool mirror_x = op == CanvasOrientation::RotateCcw || op == CanvasOrientation::Rotate180 ||
                          op == CanvasOrientation::FlipHorizontal;
    const bool mirror_y = op == CanvasOrientation::RotateCw || op == CanvasOrientation::Rotate180 ||
                          op == CanvasOrientation::FlipVertical;
    if (mirror_x) {
        MirrorLines(guides.vertical, width);
    }
    if (mirror_y) {
        MirrorLines(guides.horizontal, height);
    }
    if (SwapsDimensions(op)) {
        std::swap(guides.vertical, guides.horizontal);
    }
}

double BestDelta(const std::vector<double>& lines, std::initializer_list<double> values, double reach) {
    double best = 0;
    double best_distance = reach;
    for (const double value : values) {
        for (const double line : lines) {
            const double distance = std::abs(line - value);
            if (distance <= best_distance) {
                best_distance = distance;
                best = line - value;
            }
        }
    }
    return best;
}

} // namespace

double MarginUnitPx(MarginUnit unit, double dpi) noexcept {
    switch (unit) {
        case MarginUnit::Pixels: return 1;
        case MarginUnit::Millimeters: return dpi / kMmPerInch;
        case MarginUnit::Centimeters: return dpi / kMmPerInch * kMmPerCm;
    }
    return 1;
}

bool SheetMargins::Valid() const noexcept {
    const auto ok = [](double value) { return std::isfinite(value) && value >= 0 && value <= kMaxMarginValue; };
    return static_cast<uint8_t>(unit) < kMarginUnitCount && ok(top) && ok(bottom) && ok(left) && ok(right) &&
           ok(bleed);
}

MarginLines MarginLinesOf(const SheetMargins& margins, int32_t width, int32_t height, double dpi) {
    MarginLines out;
    if (margins.Empty() || !margins.Valid()) {
        return out;
    }
    const double unit = MarginUnitPx(margins.unit, dpi);
    // Linha em px inteiro, para o encaixe cair na borda de um pixel.
    const auto box = [&](double left, double top, double right, double bottom) -> std::optional<SheetBox> {
        const SheetBox b{std::round(left * unit), std::round(top * unit), width - std::round(right * unit),
                         height - std::round(bottom * unit)};
        return b.Empty() ? std::nullopt : std::optional<SheetBox>(b);
    };
    const double cut = margins.bleed;
    if (cut > 0) {
        out.cut = box(cut, cut, cut, cut);
    }
    if (margins.top > 0 || margins.bottom > 0 || margins.left > 0 || margins.right > 0) {
        out.safe = box(cut + margins.left, cut + margins.top, cut + margins.right, cut + margins.bottom);
    }
    return out;
}

SnapLines SnapLinesOf(const SheetGuides& guides, int32_t width, int32_t height, double dpi) {
    SnapLines lines{guides.vertical, guides.horizontal};
    const MarginLines margins = MarginLinesOf(guides.margins, width, height, dpi);
    for (const std::optional<SheetBox>& box : {margins.cut, margins.safe}) {
        if (box) {
            lines.x.insert(lines.x.end(), {box->x0, box->x1});
            lines.y.insert(lines.y.end(), {box->y0, box->y1});
        }
    }
    return lines;
}

double SnapDelta(const std::vector<double>& lines, double value, double reach) noexcept {
    return BestDelta(lines, {value}, reach);
}

Vec2 SnapPoint(const SnapLines& lines, Vec2 point, double reach) noexcept {
    return Vec2(point.x + SnapDelta(lines.x, point.x, reach), point.y + SnapDelta(lines.y, point.y, reach));
}

Vec2 SnapBoxDelta(const SnapLines& lines, const SheetBox& box, double reach) noexcept {
    return Vec2(BestDelta(lines.x, {(box.x0 + box.x1) / 2, box.x0, box.x1}, reach),
                BestDelta(lines.y, {(box.y0 + box.y1) / 2, box.y0, box.y1}, reach));
}

void ApplySheetChange(SheetGuides& guides, const SheetChange& change) {
    if (change.turn) {
        TurnGuides(guides, *change.turn, change.old_width, change.old_height);
    }
    for (double& at : guides.vertical) {
        at += change.shift_x;
    }
    for (double& at : guides.horizontal) {
        at += change.shift_y;
    }
}

SheetChange InverseOf(const SheetChange& change) noexcept {
    SheetChange back;
    back.shift_x = -change.shift_x;
    back.shift_y = -change.shift_y;
    if (change.turn) {
        const CanvasOrientation op = *change.turn;
        back.turn = op == CanvasOrientation::RotateCw    ? CanvasOrientation::RotateCcw
                    : op == CanvasOrientation::RotateCcw ? CanvasOrientation::RotateCw
                                                         : op;
        const bool swaps = SwapsDimensions(op);
        back.old_width = swaps ? change.old_height : change.old_width;
        back.old_height = swaps ? change.old_width : change.old_height;
    }
    return back;
}

} // namespace Draw
