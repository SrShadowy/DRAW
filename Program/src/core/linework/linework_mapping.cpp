#include "linework_mapping.hpp"
#include "../layers/layer.hpp"
#include <algorithm>
#include <utility>

namespace Draw {

std::vector<LineworkStrokeId> AllStrokeIds(const LineworkModel& model) {
    std::vector<LineworkStrokeId> ids;
    ids.reserve(model.Strokes().size());
    for (const LineworkStroke& stroke : model.Strokes()) {
        ids.push_back(stroke.id);
    }
    return ids;
}

RectI BoundsOfStrokes(const LineworkModel& model, const std::vector<LineworkStrokeId>& ids) {
    RectI bounds;
    for (const LineworkStrokeId id : ids) {
        if (const LineworkStroke* stroke = model.FindStroke(id)) {
            bounds = UnionRect(bounds, stroke->bounds);
        }
    }
    return bounds;
}

LineworkModel FilterStrokes(const LineworkModel& model, const std::vector<LineworkStrokeId>& ids, bool keep) {
    LineworkModel filtered;
    for (const LineworkStroke& stroke : model.Strokes()) {
        const bool listed = std::find(ids.begin(), ids.end(), stroke.id) != ids.end();
        if (listed == keep) {
            filtered.InsertStroke(stroke, filtered.Strokes().size());
        }
    }
    return filtered;
}

LineworkChangeLog MapLineworkStrokes(Layer& layer, const std::vector<LineworkStrokeId>& ids,
                                     const std::function<void(ControlNode&)>& map, const RectI& limits,
                                     RectI* dirty) {
    LineworkChangeLog log;
    LineworkModel* model = layer.Linework();
    if (!model) {
        return log;
    }
    RectI area;
    for (const LineworkStrokeId id : ids) {
        const LineworkStroke* current = model->FindStroke(id);
        if (!current) {
            continue;   // outro participante da sala o apagou no meio do gesto
        }
        LineworkStroke before = *current;
        LineworkStroke mapped = before;
        std::for_each(mapped.nodes.begin(), mapped.nodes.end(), map);
        area = UnionRect(area, before.bounds);
        if (const auto changed = model->ReplaceStroke(id, std::move(mapped))) {
            area = UnionRect(area, *changed);
            log.RecordReplace(std::move(before), *model, id);
        }
    }
    RasterizeLineworkArea(layer, area, limits);
    if (dirty) {
        *dirty = area;
    }
    return log;
}

} // namespace Draw
