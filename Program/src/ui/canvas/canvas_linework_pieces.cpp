#include "canvas_linework_pieces.hpp"
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

// Dois pedaços do mesmo traço são iguais se começam e acabam no mesmo lugar.
bool SamePiece(const LineworkStroke& a, const LineworkStroke& b) {
    const auto same = [](Vec2 p, Vec2 q) { return p.x == q.x && p.y == q.y; };
    return a.nodes.size() == b.nodes.size() && a.is_closed == b.is_closed &&
           same(a.nodes.front().position, b.nodes.front().position) &&
           same(a.nodes.back().position, b.nodes.back().position);
}

// Troca os pedaços `ids` por `pieces`, mexendo só nos que mudaram.
RectI SyncPieces(DocumentTransaction& tx, Layer& layer, std::vector<LineworkStrokeId>& ids,
                 std::vector<LineworkStroke> pieces) {
    const LineworkModel& model = *layer.Linework();
    RectI dirty;
    for (size_t i = pieces.size(); i < ids.size(); ++i) {
        dirty = UnionRect(dirty, tx.RemoveLineworkStroke(layer.Id(), ids[i]));
    }
    ids.resize(std::min(ids.size(), pieces.size()));
    for (size_t i = 0; i < pieces.size(); ++i) {
        if (i < ids.size()) {
            const LineworkStroke* current = model.FindStroke(ids[i]);
            if (current && !SamePiece(*current, pieces[i])) {
                dirty = UnionRect(dirty, tx.ReplaceLineworkStroke(layer.Id(), ids[i], std::move(pieces[i])));
            }
            continue;
        }
        const auto below = model.IndexOfStroke(ids.back());
        RectI added;
        const LineworkStrokeId id = tx.AddLineworkStroke(layer.Id(), std::move(pieces[i]), &added,
                                                         below ? *below + 1 : kLineworkTopIndex);
        if (id == kInvalidStrokeId) {
            break;
        }
        ids.push_back(id);
        dirty = UnionRect(dirty, added);
    }
    return dirty;
}

} // namespace

RectI ReplaceWithPieces(DocumentTransaction& tx, Layer& layer, LineworkStrokeId id, std::vector<LineworkStroke> pieces) {
    std::vector<LineworkStrokeId> ids{id};
    return SyncPieces(tx, layer, ids, std::move(pieces));
}

void CollectErased(const LineworkModel& model, std::vector<LineworkEraseWork>& works, Vec2 from, Vec2 to,
                   double radius) {
    std::vector<LineworkStrokeId> known;
    for (LineworkEraseWork& work : works) {
        known.insert(known.end(), work.pieces.begin(), work.pieces.end());
        if (work.pieces.empty()) {
            continue;   // já sumiu inteiro
        }
        const std::vector<CurveRange> ranges = RangesUnderBrush(work.original, from, to, radius);
        if (!ranges.empty()) {
            MergeRanges(work.erased, ranges);
            work.pending = true;
        }
    }
    for (const LineworkStroke& stroke : model.Strokes()) {
        if (std::find(known.begin(), known.end(), stroke.id) != known.end()) {
            continue;
        }
        std::vector<CurveRange> ranges = RangesUnderBrush(stroke, from, to, radius);
        if (!ranges.empty()) {
            LineworkEraseWork work{stroke, {}, {stroke.id}, true};
            MergeRanges(work.erased, ranges);
            works.push_back(std::move(work));
        }
    }
}

RectI ApplyErased(DocumentTransaction& tx, Layer& layer, std::vector<LineworkEraseWork>& works) {
    RectI dirty;
    for (LineworkEraseWork& work : works) {
        if (std::exchange(work.pending, false)) {
            dirty = UnionRect(dirty, SyncPieces(tx, layer, work.pieces, RemainingPieces(work.original, work.erased)));
        }
    }
    return dirty;
}

} // namespace Draw
