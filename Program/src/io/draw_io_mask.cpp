#include "draw_io_mask.hpp"
#include "draw_format.hpp"
#include <cstring>
#include <vector>

namespace Draw {

namespace {

std::vector<int32_t> InactiveMaskIds(const Canvas& canvas) {
    std::vector<int32_t> ids;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->HasMask() && !layer->IsMaskActive()) {
            ids.push_back(layer->Id());
        }
    }
    return ids;
}

} // namespace

bool HasInactiveMask(const Canvas& canvas) noexcept {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->HasMask() && !layer->IsMaskActive()) {
            return true;
        }
    }
    return false;
}

Status WriteMaskOffChunk(std::ostream& file, const Canvas& canvas, bool even_if_empty) {
    const std::vector<int32_t> ids = InactiveMaskIds(canvas);
    if (ids.empty() && !even_if_empty) {
        return Status::Success;
    }
    DrawMaskOffChunkHeader hdr{};
    std::memcpy(hdr.magic, DRAW_MASK_OFF_MAGIC, sizeof(hdr.magic));
    hdr.version = DRAW_MASK_OFF_VERSION;
    hdr.layer_count = static_cast<uint32_t>(ids.size());
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    file.write(reinterpret_cast<const char*>(ids.data()), static_cast<std::streamsize>(ids.size() * sizeof(int32_t)));
    return file.good() ? Status::Success : Status::IOError;
}

Status ReadMaskOffChunk(std::istream& file, Canvas& out_canvas) {
    DrawMaskOffChunkHeader hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    const bool ours = file.gcount() == static_cast<std::streamsize>(sizeof(hdr)) &&
                      std::memcmp(hdr.magic, DRAW_MASK_OFF_MAGIC, sizeof(hdr.magic)) == 0 &&
                      hdr.version == DRAW_MASK_OFF_VERSION;
    if (!ours) {
        return Status::Success;   // sem o apêndice, ou cauda desconhecida (ignorada, como no de contorno)
    }
    if (hdr.layer_count > out_canvas.LayerCount()) {
        return Status::CorruptedData;
    }
    for (uint32_t i = 0; i < hdr.layer_count; ++i) {
        int32_t layer_id = 0;
        file.read(reinterpret_cast<char*>(&layer_id), sizeof(layer_id));
        Layer* layer = file.good() ? out_canvas.FindLayerById(layer_id) : nullptr;
        if (!layer) {
            return Status::CorruptedData;
        }
        layer->SetMaskActive(false);
    }
    return Status::Success;
}

} // namespace Draw
