#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include "sai2_header.hpp"
#include <string>
#include <vector>
#include <fstream>
#include <unordered_map>

namespace Draw {

class Sai2Reader {
public:
    Sai2Reader() noexcept = default;
    ~Sai2Reader() noexcept = default;

    Status LoadFromFile(const std::string& filepath, Canvas& out_canvas);

private:
    struct LayerMeta {
        LayerPtr layer;
        int32_t tx1 = 0;
        int32_t ty1 = 0;
        int32_t tw = 0;
        int32_t th = 0;
    };

    Status ReadHeader(std::ifstream& file, Sai2FileHeader& out_header);
    Status ReadChunkIndex(std::ifstream& file, uint32_t chunk_count, std::vector<Sai2IndexEntry>& out_chunks);
    Status ProcessLayerChunk(std::ifstream& file, const Sai2IndexEntry& chunk, Canvas& canvas, std::unordered_map<uint32_t, LayerMeta>& layers);
    Status ProcessLpixChunk(std::ifstream& file, const Sai2IndexEntry& chunk, const LayerMeta& meta, int32_t canvas_w, int32_t canvas_h);
    Status ProcessFpixChunk(std::ifstream& file, const Sai2IndexEntry& chunk, Layer& layer);
};

} // namespace Draw
