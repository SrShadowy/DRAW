#include "drop_map.hpp"

#include "float_frame.hpp"
#include "live_shell.hpp"
#include <algorithm>
#include <optional>

namespace Draw::Zones {

namespace {

constexpr int kSlotGapPx = 6;
constexpr int kSlotBarPx = 40;
constexpr int kSlotColumnPx = 96;
constexpr int kSlotFloatWidthPx = 320;
constexpr int kInsertPx = 4;
// Perto da beirada de cima ou de baixo entra ao lado; no miolo, vira aba.
constexpr double kBesideShare = 0.28;

// As zonas soltas ficam por cima do desenho: os lugares vagos desviam delas.
QRect FreeOfOverlays(const LiveShell& shell) {
    QRect free = shell.CenterRect().adjusted(kSlotGapPx, kSlotGapPx, -kSlotGapPx, -kSlotGapPx);
    for (const ZoneId id : kAllZones) {
        const ZoneSpec& zone = shell.Spec().At(id);
        if (!zone.on || zone.ModeInUse() == ZoneMode::Fixed) {
            continue;
        }
        const QRect area = shell.ZoneRect(id).adjusted(-kSlotGapPx, -kSlotGapPx, kSlotGapPx, kSlotGapPx);
        if (id == ZoneId::Bottom || id == ZoneId::Float) {
            free.setBottom(std::min(free.bottom(), area.top()));
        } else if (IsHorizontal(id)) {
            free.setTop(std::max(free.top(), area.bottom()));
        } else if (IsLeftSide(id)) {
            free.setLeft(std::max(free.left(), area.right()));
        } else {
            free.setRight(std::min(free.right(), area.left()));
        }
    }
    return free;
}

struct Hit {
    size_t index = 0;
    enum class Part { Before, After, Middle } part = Part::After;
    QRect rect;
};

// A peça debaixo do ponteiro ou, no vão entre elas, a seguinte.
template <typename RectOf>
std::optional<Hit> HitPiece(const std::vector<ZoneFrame::ShownPiece>& pieces, bool horizontal, const QPoint& pos,
                            const RectOf& rect_of) {
    for (size_t i = 0; i < pieces.size(); ++i) {
        const QRect rect = pieces[i].tabbed ? QRect() : rect_of(i);
        if (rect.isEmpty()) {
            continue;
        }
        const int along = horizontal ? pos.x() - rect.left() : pos.y() - rect.top();
        const int length = horizontal ? rect.width() : rect.height();
        if (along >= length) {
            continue;
        }
        const bool panel = !pieces[i].as_button && IsPanel(pieces[i].id);
        if (panel && along > length * kBesideShare && along < length * (1.0 - kBesideShare)) {
            return Hit{i, Hit::Part::Middle, rect};
        }
        return Hit{i, along < length / 2 ? Hit::Part::Before : Hit::Part::After, rect};
    }
    return std::nullopt;
}

QRect InsertMark(const QRect& area, const QRect& piece, bool horizontal, bool after) {
    if (horizontal) {
        return {(after ? piece.right() : piece.left()) - kInsertPx / 2, area.top(), kInsertPx, area.height()};
    }
    return {area.left(), (after ? piece.bottom() : piece.top()) - kInsertPx / 2, area.width(), kInsertPx};
}

DropTarget InZone(const LiveShell& shell, ZoneId id, const QPoint& pos) {
    const ZoneFrame& frame = shell.Frame(id);
    const bool horizontal = IsHorizontal(id);
    DropTarget target;
    target.kind = DropTarget::Kind::Zone;
    target.zone = id;
    target.area = shell.ZoneRect(id);
    target.mark = target.area;
    const auto rect_of = [&](size_t i) { return shell.PieceRect(id, static_cast<int>(i)); };
    const auto hit = HitPiece(frame.Pieces(), horizontal, pos, rect_of);
    if (!hit) {
        return target;   // depois da última
    }
    const QString& piece = frame.Pieces()[hit->index].id;
    if (hit->part == Hit::Part::Middle) {
        target.kind = DropTarget::Kind::Tab;
        target.neighbour = piece;
        target.mark = hit->rect;
        return target;
    }
    const bool after = hit->part == Hit::Part::After;
    target.at = static_cast<int>(shell.Spec().At(id).pieces.indexOf(piece)) + (after ? 1 : 0);
    target.mark = InsertMark(target.area, hit->rect, horizontal, after);
    return target;
}

DropTarget InFloat(const LiveShell& shell, const FloatFrame& frame, const QPoint& pos) {
    DropTarget target;
    target.area = frame.geometry();
    target.kind = DropTarget::Kind::Beside;
    const auto rect_of = [&](size_t i) {
        const QWidget* box = frame.Pieces()[i].widget;
        return box ? QRect(box->mapTo(&shell, QPoint(0, 0)), box->size()) : QRect();
    };
    const auto hit = HitPiece(frame.Pieces(), false, pos, rect_of);
    if (!hit) {
        target.neighbour = frame.Pieces().back().id;
        target.after = true;
        target.mark = InsertMark(target.area, rect_of(frame.Pieces().size() - 1), false, true);
        return target;
    }
    target.neighbour = frame.Pieces()[hit->index].id;
    if (hit->part == Hit::Part::Middle) {
        target.kind = DropTarget::Kind::Tab;
        target.mark = hit->rect;
        return target;
    }
    target.after = hit->part == Hit::Part::After;
    target.mark = InsertMark(target.area, hit->rect, false, target.after);
    return target;
}

} // namespace

ZoneRects VacantSlots(const LiveShell& shell) {
    ZoneRects rects{};
    QRect free = FreeOfOverlays(shell);
    const auto off = [&](ZoneId id) { return !shell.Spec().At(id).on; };
    for (const ZoneId id : {ZoneId::Top1, ZoneId::Top2, ZoneId::Top3}) {
        if (off(id)) {
            rects[static_cast<size_t>(id)] = QRect(free.left(), free.top(), free.width(), kSlotBarPx);
            free.setTop(free.top() + kSlotBarPx + kSlotGapPx);
        }
    }
    if (off(ZoneId::Bottom)) {
        rects[static_cast<size_t>(ZoneId::Bottom)] =
            QRect(free.left(), free.bottom() - kSlotBarPx + 1, free.width(), kSlotBarPx);
        free.setBottom(free.bottom() - kSlotBarPx - kSlotGapPx);
    }
    for (const ZoneId id : {ZoneId::Left1, ZoneId::Left2, ZoneId::Right1, ZoneId::Right2}) {
        if (!off(id)) {
            continue;
        }
        const int left = IsLeftSide(id) ? free.left() : free.right() - kSlotColumnPx + 1;
        rects[static_cast<size_t>(id)] = QRect(left, free.top(), kSlotColumnPx, free.height());
        if (IsLeftSide(id)) {
            free.setLeft(free.left() + kSlotColumnPx + kSlotGapPx);
        } else {
            free.setRight(free.right() - kSlotColumnPx - kSlotGapPx);
        }
    }
    if (off(ZoneId::Float)) {
        const int width = std::min(kSlotFloatWidthPx, free.width());
        rects[static_cast<size_t>(ZoneId::Float)] =
            QRect(free.center().x() - width / 2, free.bottom() - kSlotBarPx + 1, width, kSlotBarPx);
    }
    return rects;
}

DropTarget FindDropTarget(const LiveShell& shell, const ZoneRects& vacant, const QPoint& pos) {
    const std::vector<FloatFrame*>& floats = shell.Floats();
    for (auto frame = floats.rbegin(); frame != floats.rend(); ++frame) {
        if (!(*frame)->OwnWindow() && (*frame)->isVisible() && (*frame)->geometry().contains(pos)) {
            return InFloat(shell, **frame, pos);
        }
    }
    // Zonas por cima do desenho antes das encostadas.
    for (const bool overlay : {true, false}) {
        for (const ZoneId id : kAllZones) {
            const ZoneSpec& zone = shell.Spec().At(id);
            if (zone.on && (zone.ModeInUse() != ZoneMode::Fixed) == overlay && shell.ZoneRect(id).contains(pos)) {
                return InZone(shell, id, pos);
            }
        }
    }
    for (const ZoneId id : kAllZones) {
        const QRect& slot = vacant[static_cast<size_t>(id)];
        if (slot.contains(pos)) {
            DropTarget target;
            target.kind = DropTarget::Kind::Zone;
            target.zone = id;
            target.area = slot;
            target.mark = slot;
            return target;
        }
    }
    return {};
}

} // namespace Draw::Zones
