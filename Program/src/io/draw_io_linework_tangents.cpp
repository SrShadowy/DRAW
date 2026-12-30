#include "draw_io_linework_tangents.hpp"
#include "draw_format.hpp"
#include "../core/linework/linework_rasterizer.hpp"
#include <cstring>
#include <map>
#include <utility>
#include <vector>

namespace Draw {

namespace {

using StrokeKey = std::pair<int32_t, LineworkStrokeId>;   // camada e traço

// Chama `visit(camada, traço, índice, nó)` nos nós com alguma direção fixa.
template <typename Visit>
void VisitFixedNodes(const Canvas& canvas, const Visit& visit) {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer || !layer->Linework()) {
            continue;
        }
        for (const LineworkStroke& stroke : layer->Linework()->Strokes()) {
            for (size_t n = 0; n < stroke.nodes.size(); ++n) {
                if (stroke.nodes[n].tangent_in || stroke.nodes[n].tangent_out) {
                    visit(*layer, stroke, n, stroke.nodes[n]);
                }
            }
        }
    }
}

DrawLineworkTangent RecordOf(const Layer& layer, const LineworkStroke& stroke, size_t index, const ControlNode& node) {
    DrawLineworkTangent rec{};
    rec.layer_id = layer.Id();
    rec.stroke_id = stroke.id;
    rec.node = static_cast<uint32_t>(index);
    if (node.tangent_in) {
        rec.sides |= DRAW_LINEWORK_TANGENT_IN;
        rec.in_x = node.tangent_in->x;
        rec.in_y = node.tangent_in->y;
    }
    if (node.tangent_out) {
        rec.sides |= DRAW_LINEWORK_TANGENT_OUT;
        rec.out_x = node.tangent_out->x;
        rec.out_y = node.tangent_out->y;
    }
    return rec;
}

// Direções de um traço só; os registros podem vir em qualquer ordem.
Status ApplyToStroke(Canvas& canvas, const StrokeKey& key, const std::vector<DrawLineworkTangent>& records) {
    Layer* layer = canvas.FindLayerById(key.first);
    LineworkModel* model = layer ? layer->Linework() : nullptr;
    const LineworkStroke* current = model ? model->FindStroke(key.second) : nullptr;
    if (!current) {
        return Status::CorruptedData;
    }
    LineworkStroke stroke = *current;
    for (const DrawLineworkTangent& rec : records) {
        if (rec.node >= stroke.nodes.size()) {
            return Status::CorruptedData;
        }
        ControlNode& node = stroke.nodes[rec.node];
        if (rec.sides & DRAW_LINEWORK_TANGENT_IN) {
            node.tangent_in = Vec2(rec.in_x, rec.in_y);
        }
        if (rec.sides & DRAW_LINEWORK_TANGENT_OUT) {
            node.tangent_out = Vec2(rec.out_x, rec.out_y);
        }
    }
    return model->ReplaceStroke(key.second, std::move(stroke)) ? Status::Success : Status::CorruptedData;
}

} // namespace

bool HasFixedTangents(const Canvas& canvas) noexcept {
    bool found = false;
    VisitFixedNodes(canvas, [&found](const Layer&, const LineworkStroke&, size_t, const ControlNode&) { found = true; });
    return found;
}

Status WriteLineworkTangentChunk(std::ostream& file, const Canvas& canvas) {
    DrawLineworkTangentChunkHeader hdr{};
    VisitFixedNodes(canvas, [&hdr](const Layer&, const LineworkStroke&, size_t, const ControlNode&) { ++hdr.node_count; });
    if (hdr.node_count == 0) {
        return Status::Success;
    }
    std::memcpy(hdr.magic, DRAW_LINEWORK_TANGENT_MAGIC, sizeof(hdr.magic));
    hdr.version = DRAW_LINEWORK_TANGENT_VERSION;
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    VisitFixedNodes(canvas, [&file](const Layer& layer, const LineworkStroke& stroke, size_t n, const ControlNode& node) {
        const DrawLineworkTangent rec = RecordOf(layer, stroke, n, node);
        file.write(reinterpret_cast<const char*>(&rec), sizeof(rec));
    });
    return file.good() ? Status::Success : Status::IOError;
}

Status ReadLineworkTangentChunk(std::istream& file, Canvas& out_canvas) {
    DrawLineworkTangentChunkHeader hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    const bool ours = file.gcount() == static_cast<std::streamsize>(sizeof(hdr)) &&
                      std::memcmp(hdr.magic, DRAW_LINEWORK_TANGENT_MAGIC, sizeof(hdr.magic)) == 0 &&
                      hdr.version == DRAW_LINEWORK_TANGENT_VERSION;
    if (!ours) {
        return Status::Success;   // sem o apêndice, ou cauda desconhecida (ignorada, como nos outros)
    }
    if (hdr.node_count > DRAW_LINEWORK_MAX_TOTAL_NODES) {
        return Status::CorruptedData;
    }
    std::map<StrokeKey, std::vector<DrawLineworkTangent>> by_stroke;
    for (uint32_t i = 0; i < hdr.node_count; ++i) {
        DrawLineworkTangent rec{};
        file.read(reinterpret_cast<char*>(&rec), sizeof(rec));
        if (!file.good()) {
            return Status::CorruptedData;
        }
        by_stroke[{rec.layer_id, rec.stroke_id}].push_back(rec);
    }
    Layer* last = nullptr;
    const auto rasterize = [&out_canvas](Layer& layer) {
        RasterizeLineworkInCanvas(*layer.Linework(), layer.Grid(), out_canvas.Width(), out_canvas.Height());
    };
    for (const auto& [key, records] : by_stroke) {   // o mapa junta os traços da mesma camada
        const Status status = ApplyToStroke(out_canvas, key, records);
        if (!IsOk(status)) {
            return status;
        }
        Layer* layer = out_canvas.FindLayerById(key.first);
        if (last && layer != last) {
            rasterize(*last);
        }
        last = layer;
    }
    if (last) {
        rasterize(*last);
    }
    return Status::Success;
}

} // namespace Draw
