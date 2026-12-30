#include "draw_io_isolated.hpp"
#include "draw_format.hpp"
#include <cstring>
#include <vector>

namespace Draw {

namespace {

std::vector<int32_t> IsolatedFolderIds(const Canvas& canvas) {
    std::vector<int32_t> ids;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->IsolatesContent()) {
            ids.push_back(layer->Id());
        }
    }
    return ids;
}

} // namespace

bool HasIsolatedFolder(const Canvas& canvas) noexcept {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->IsolatesContent()) {
            return true;
        }
    }
    return false;
}

Status WriteIsolatedChunk(std::ostream& file, const Canvas& canvas, bool even_if_empty) {
    const std::vector<int32_t> ids = IsolatedFolderIds(canvas);
    if (ids.empty() && !even_if_empty) {
        return Status::Success;
    }
    DrawIsolatedChunkHeader hdr{};
    std::memcpy(hdr.magic, DRAW_ISOLATED_MAGIC, sizeof(hdr.magic));
    hdr.version = DRAW_ISOLATED_VERSION;
    hdr.folder_count = static_cast<uint32_t>(ids.size());
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    file.write(reinterpret_cast<const char*>(ids.data()), static_cast<std::streamsize>(ids.size() * sizeof(int32_t)));
    return file.good() ? Status::Success : Status::IOError;
}

Status ReadIsolatedChunk(std::istream& file, Canvas& out_canvas) {
    DrawIsolatedChunkHeader hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    const bool ours = file.gcount() == static_cast<std::streamsize>(sizeof(hdr)) &&
                      std::memcmp(hdr.magic, DRAW_ISOLATED_MAGIC, sizeof(hdr.magic)) == 0 &&
                      hdr.version == DRAW_ISOLATED_VERSION;
    if (!ours) {
        return Status::Success;   // sem o apêndice, ou cauda desconhecida (ignorada, como nos outros)
    }
    if (hdr.folder_count > out_canvas.LayerCount()) {
        return Status::CorruptedData;
    }
    for (uint32_t i = 0; i < hdr.folder_count; ++i) {
        int32_t folder_id = 0;
        file.read(reinterpret_cast<char*>(&folder_id), sizeof(folder_id));
        Layer* folder = file.good() ? out_canvas.FindLayerById(folder_id) : nullptr;
        if (!folder || folder->Type() != LayerType::Folder) {
            return Status::CorruptedData;
        }
        folder->SetIsolated(true);
    }
    return Status::Success;
}

} // namespace Draw
