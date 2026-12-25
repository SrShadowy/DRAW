#include "linework_history.hpp"
#include "../layers/layer.hpp"
#include "linework_rasterizer.hpp"
#include <algorithm>

namespace Draw {

namespace {

size_t StrokeBytes(const std::optional<LineworkStroke>& stroke) noexcept {
    if (!stroke) {
        return 0;
    }
    // capacity(), nao size(): e a memoria realmente alocada que conta no orcamento (I3).
    return sizeof(LineworkStroke) + stroke->nodes.capacity() * sizeof(ControlNode);
}

RectI BoundsOf(const std::optional<LineworkStroke>& stroke) noexcept {
    return stroke ? stroke->bounds : RectI();
}

bool SameNodes(const LineworkStroke& a, const LineworkStroke& b) noexcept {
    return std::equal(a.nodes.begin(), a.nodes.end(), b.nodes.begin(), b.nodes.end(),
                      [](const ControlNode& p, const ControlNode& q) {
                          return p.position.x == q.position.x && p.position.y == q.position.y &&
                                 p.pressure == q.pressure && p.weight == q.weight && p.color == q.color;
                      });
}

} // namespace

LineworkStrokeChange* LineworkChangeLog::MergeableLast(LineworkStrokeId id) noexcept {
    if (changes_.empty() || changes_.back().id != id) {
        return nullptr;
    }
    return &changes_.back();
}

void LineworkChangeLog::RecordAdd(const LineworkModel& model, LineworkStrokeId id) {
    const LineworkStroke* stroke = model.FindStroke(id);
    const auto index = model.IndexOfStroke(id);
    if (!stroke || !index) {
        return;
    }
    LineworkStrokeChange change;
    change.id = id;
    change.after = *stroke;
    change.after_index = *index;
    changes_.push_back(std::move(change));
}

void LineworkChangeLog::RecordRemove(LineworkStroke removed, size_t index) {
    if (LineworkStrokeChange* last = MergeableLast(removed.id)) {
        last->after.reset();
        if (!last->before) {
            changes_.pop_back();   // adicionado e removido na mesma transação: não deixa rastro
        }
        return;
    }
    LineworkStrokeChange change;
    change.id = removed.id;
    change.before = std::move(removed);
    change.before_index = index;
    changes_.push_back(std::move(change));
}

void LineworkChangeLog::RecordReplace(LineworkStroke before, const LineworkModel& model, LineworkStrokeId id) {
    const LineworkStroke* current = model.FindStroke(id);
    const auto index = model.IndexOfStroke(id);
    if (!current || !index) {
        return;
    }
    if (LineworkStrokeChange* last = MergeableLast(id)) {
        last->after = *current;
        last->after_index = *index;
        return;
    }
    LineworkStrokeChange change;
    change.id = id;
    change.before = std::move(before);
    change.before_index = *index;
    change.after = *current;
    change.after_index = *index;
    changes_.push_back(std::move(change));
}

void LineworkChangeLog::Append(LineworkChangeLog&& child) {
    for (LineworkStrokeChange& change : child.changes_) {
        changes_.push_back(std::move(change));
    }
    child.changes_.clear();
}

bool LineworkChangeLog::LeadsTo(const LineworkModel& model) const noexcept {
    const auto& strokes = model.Strokes();
    return std::equal(changes_.begin(), changes_.end(), strokes.begin(), strokes.end(),
                      [](const LineworkStrokeChange& change, const LineworkStroke& stroke) {
                          return change.id == stroke.id && change.before && change.after &&
                                 SameNodes(*change.after, stroke);
                      });
}

void LineworkChangeLog::ContinueFrom(const LineworkChangeLog& previous) {
    for (LineworkStrokeChange& change : changes_) {
        for (const LineworkStrokeChange& earlier : previous.changes_) {
            if (earlier.id == change.id && earlier.before) {
                change.before = earlier.before;
                change.before_index = earlier.before_index;
                break;
            }
        }
    }
}

std::vector<LineworkStrokeChange> LineworkChangeLog::NetChanges() const {
    std::vector<LineworkStrokeChange> net;
    for (const LineworkStrokeChange& change : changes_) {
        const auto same = std::find_if(net.begin(), net.end(),
                                       [&change](const LineworkStrokeChange& c) { return c.id == change.id; });
        if (same == net.end()) {
            net.push_back(change);
        } else {
            same->after = change.after;
            same->after_index = change.after_index;
        }
    }
    // Criado e apagado no mesmo gesto: ninguém mais precisa saber.
    net.erase(std::remove_if(net.begin(), net.end(),
                             [](const LineworkStrokeChange& c) { return !c.before && !c.after; }),
              net.end());
    return net;
}

RectI LineworkChangeLog::Revert(LineworkModel& model) const {
    RectI dirty;
    for (auto it = changes_.rbegin(); it != changes_.rend(); ++it) {
        if (it->after) {
            model.RemoveStroke(it->id);
        }
        if (it->before) {
            model.InsertStroke(*it->before, it->before_index);
        }
        dirty = UnionRect(dirty, UnionRect(BoundsOf(it->before), BoundsOf(it->after)));
    }
    return dirty;
}

RectI LineworkChangeLog::Reapply(LineworkModel& model) const {
    RectI dirty;
    for (const LineworkStrokeChange& change : changes_) {
        if (change.before) {
            model.RemoveStroke(change.id);
        }
        if (change.after) {
            model.InsertStroke(*change.after, change.after_index);
        }
        dirty = UnionRect(dirty, UnionRect(BoundsOf(change.before), BoundsOf(change.after)));
    }
    return dirty;
}

size_t LineworkChangeLog::Bytes() const noexcept {
    size_t bytes = sizeof(LineworkChangeLog) + changes_.capacity() * sizeof(LineworkStrokeChange);
    for (const LineworkStrokeChange& change : changes_) {
        bytes += sizeof(LineworkStrokeChange) + StrokeBytes(change.before) + StrokeBytes(change.after);
    }
    return bytes;
}

void RasterizeLineworkArea(Layer& layer, const RectI& dirty, const RectI& limits) {
    const LineworkModel* model = layer.Linework();
    if (!model || dirty.IsEmpty()) {
        return;
    }
    // Ladrilho que ficou além do limite (a camada andou) sai sem ser refeito.
    std::vector<uint64_t> beyond;
    for (const auto& [key, _] : layer.Grid().Tiles()) {
        const int32_t x = SparseGrid::KeyToTileX(key) * Tile::SIZE;
        const int32_t y = SparseGrid::KeyToTileY(key) * Tile::SIZE;
        const RectI tile(x, y, x + Tile::SIZE, y + Tile::SIZE);
        if (tile.Intersected(limits).IsEmpty() && !tile.Intersected(dirty).IsEmpty()) {
            beyond.push_back(key);
        }
    }
    for (const uint64_t key : beyond) {
        layer.Grid().RemoveTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
    }
    RasterizeLinework(*model, layer.Grid(), dirty.Intersected(limits));
    layer.BumpRevision();
}

} // namespace Draw
