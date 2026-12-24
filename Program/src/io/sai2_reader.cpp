#include "sai2_reader.hpp"
#include "sai2_tile_decoder.hpp"
#include "chunk_tags.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

constexpr uint32_t kMaxChunkIndexCount = 10000;
constexpr uint16_t kMaxUtf16NameChars = 256;
constexpr uint32_t kMaxFpixTileBytes = 0x80000u;
constexpr double kSaiDpiFixedScale = 65536.0;
constexpr double kSaiDefaultDpi = 300.0;

// Bytes entre a posição atual e o fim do arquivo: o que o arquivo declara não pode passar disso.
uint64_t BytesLeft(std::ifstream& file) {
    const std::streamoff here = file.tellg();
    file.seekg(0, std::ios::end);
    const std::streamoff end = file.tellg();
    file.seekg(here, std::ios::beg);
    return (here < 0 || end < here) ? 0 : static_cast<uint64_t>(end - here);
}

BlendMode MapFourCCToBlendMode(uint32_t blend_fcc) noexcept {
    switch (blend_fcc) {
        case FourCC::MULT:
            return BlendMode::Multiply;
        case FourCC::SCRN:
            return BlendMode::Screen;
        case FourCC::OVER:
            return BlendMode::Overlay;
        case FourCC::LUMI:
            return BlendMode::Luminosity;
        case FourCC::SHAD:
            return BlendMode::Shade;
        default:
            return BlendMode::Normal;
    }
}

std::string ReadLayerSubchunks(std::ifstream& file, uint32_t layer_id) {
    std::string layer_name = TranslateUiText("Draw::UiText", "Camada ") + std::to_string(layer_id);
    uint32_t sub_fcc = 0;
    uint32_t sub_len = 0;

    while (file.read(reinterpret_cast<char*>(&sub_fcc), 4)) {
        if (sub_fcc == 0) {
            break;
        }
        if (!file.read(reinterpret_cast<char*>(&sub_len), 4)) {
            break;
        }

        if (sub_fcc == FourCC::NAME) {
            uint16_t wchar_count = 0;
            file.read(reinterpret_cast<char*>(&wchar_count), 2);
            if (wchar_count > 0 && wchar_count < kMaxUtf16NameChars) {
                std::vector<char16_t> wchars(wchar_count);
                file.read(reinterpret_cast<char*>(wchars.data()), wchar_count * 2);
                layer_name = Sai2Codec::Utf16ToUtf8(wchars.data(), wchar_count);
            }
            const int rem = static_cast<int>(sub_len) - (2 + wchar_count * 2);
            if (rem > 0) {
                file.seekg(rem, std::ios::cur);
            }
        } else {
            file.seekg(sub_len, std::ios::cur);
        }

        const uint32_t pad = (4 - (sub_len % 4)) % 4;
        if (pad > 0) {
            file.seekg(pad, std::ios::cur);
        }
    }

    return layer_name;
}

} // namespace

Status Sai2Reader::ReadHeader(std::ifstream& file, Sai2FileHeader& out_header) {
    file.seekg(0, std::ios::beg);
    file.read(reinterpret_cast<char*>(&out_header), sizeof(Sai2FileHeader));
    if (file.gcount() != sizeof(Sai2FileHeader)) {
        return Status::IOError;
    }
    return Sai2HeaderValidator::Validate(out_header);
}

Status Sai2Reader::ReadChunkIndex(
    std::ifstream& file,
    uint32_t chunk_count,
    std::vector<Sai2IndexEntry>& out_chunks
) {
    file.seekg(sizeof(Sai2FileHeader), std::ios::beg);
    constexpr size_t kEntrySize = sizeof(Sai2IndexEntry);

    if (chunk_count > 0 && chunk_count < kMaxChunkIndexCount) {
        out_chunks.resize(chunk_count);
        file.read(reinterpret_cast<char*>(out_chunks.data()), chunk_count * kEntrySize);
        if (file.gcount() != static_cast<std::streamsize>(chunk_count * kEntrySize)) {
            return Status::CorruptedData;
        }
        return Status::Success;
    }

    Sai2IndexEntry entry{};
    while (file.read(reinterpret_cast<char*>(&entry), kEntrySize)) {
        if (entry.fourcc == 0) {
            break;
        }
        out_chunks.push_back(entry);
    }

    return out_chunks.empty() ? Status::CorruptedData : Status::Success;
}

Status Sai2Reader::ProcessLayerChunk(
    std::ifstream& file,
    const Sai2IndexEntry& chunk,
    Canvas& canvas,
    std::unordered_map<uint32_t, LayerMeta>& layers
) {
    file.seekg(static_cast<std::streamoff>(chunk.offset), std::ios::beg);

    Sai2LayerHeader lh{};
    if (!file.read(reinterpret_cast<char*>(&lh), sizeof(Sai2LayerHeader))) {
        return Status::IOError;
    }

    const std::string layer_name = ReadLayerSubchunks(file, chunk.layer_id);

    LayerPtr layer = canvas.AddLayer(layer_name);
    layer->SetOpacity(static_cast<float>(lh.opacity) / 100.0f);
    layer->SetVisible(
        (lh.flags & Sai2Codec::kSaiVisibleFlagHigh) != 0 ||
        (lh.flags & Sai2Codec::kSaiVisibleFlagLow) != 0
    );
    layer->SetBlendMode(MapFourCCToBlendMode(lh.blend_mode));

    LayerMeta meta{};
    meta.layer = layer;
    meta.tx1 = lh.tile_x1;
    meta.ty1 = lh.tile_y1;
    meta.tw = lh.tile_w;
    meta.th = lh.tile_h;
    layers[chunk.layer_id] = meta;

    return Status::Success;
}

Status Sai2Reader::ProcessLpixChunk(
    std::ifstream& file,
    const Sai2IndexEntry& chunk,
    const LayerMeta& meta,
    int32_t canvas_w,
    int32_t canvas_h
) {
    if (!meta.layer || meta.th <= 0 || meta.tw <= 0) {
        return Status::Success;
    }

    file.seekg(static_cast<std::streamoff>(chunk.offset), std::ios::beg);

    uint32_t sig = 0;
    file.read(reinterpret_cast<char*>(&sig), 4);
    if (sig != FourCC::DPCM) {
        return Status::CorruptedData;
    }

    if (static_cast<uint64_t>(meta.th) * 4 > BytesLeft(file)) {
        return Status::CorruptedData;
    }
    std::vector<uint32_t> row_sizes(static_cast<size_t>(meta.th), 0);
    file.read(reinterpret_cast<char*>(row_sizes.data()), static_cast<std::streamsize>(meta.th) * 4);
    if (!file.good()) {
        return Status::CorruptedData;
    }

    uint64_t bytes_left = BytesLeft(file);
    for (int ry = 0; ry < meta.th; ++ry) {
        const uint32_t rsz = row_sizes[static_cast<size_t>(ry)];
        if (rsz == 0) {
            continue;
        }
        if (rsz > bytes_left) {
            return Status::CorruptedData;
        }
        bytes_left -= rsz;

        std::vector<uint8_t> rdata(rsz);
        file.read(reinterpret_cast<char*>(rdata.data()), rsz);
        if (!file.good()) {
            return Status::CorruptedData;
        }

        Sai2Codec::DecodeLpixRow(
            rdata.data(),
            rsz,
            meta.tx1,
            meta.ty1 + ry,
            canvas_w,
            canvas_h,
            *meta.layer
        );
    }

    return Status::Success;
}

Status Sai2Reader::ProcessFpixChunk(std::ifstream& file, const Sai2IndexEntry& chunk, Layer& layer) {
    file.seekg(static_cast<std::streamoff>(chunk.offset), std::ios::beg);

    uint32_t num_tiles = 0;
    if (!file.read(reinterpret_cast<char*>(&num_tiles), sizeof(num_tiles))) {
        return Status::IOError;
    }

    for (uint32_t i = 0; i < num_tiles; ++i) {
        int32_t tx = 0;
        int32_t ty = 0;
        uint32_t comp_size = 0;
        file.read(reinterpret_cast<char*>(&tx), sizeof(tx));
        file.read(reinterpret_cast<char*>(&ty), sizeof(ty));
        file.read(reinterpret_cast<char*>(&comp_size), sizeof(comp_size));

        if (!file.good()) {
            return Status::CorruptedData;
        }

        if (comp_size == 0 || comp_size > kMaxFpixTileBytes) {
            continue;
        }

        if (comp_size == Tile::BYTE_SIZE) {
            Tile* tile = layer.Grid().GetOrCreateTile(tx, ty);
            file.read(reinterpret_cast<char*>(tile->Data()), Tile::BYTE_SIZE);
            tile->MarkDirty();
        } else {
            file.seekg(comp_size, std::ios::cur);
        }
    }

    return Status::Success;
}

Status Sai2Reader::LoadFromFile(const std::string& filepath, Canvas& out_canvas) {
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        return Status::IOError;
    }

    Sai2FileHeader header{};
    Status status = ReadHeader(file, header);
    if (!IsOk(status)) {
        return status;
    }

    const double dpi = (header.resolution_scaled > 0)
        ? (header.resolution_scaled / kSaiDpiFixedScale)
        : kSaiDefaultDpi;
    out_canvas = Canvas(header.width, header.height, dpi);
    out_canvas.ClearLayers();

    std::vector<Sai2IndexEntry> chunks;
    status = ReadChunkIndex(file, header.chunk_count, chunks);
    if (!IsOk(status)) {
        return status;
    }

    std::vector<Sai2IndexEntry> ordered_layrs;
    for (const auto& chunk : chunks) {
        if (chunk.fourcc == FourCC::LAYR) {
            ordered_layrs.push_back(chunk);
        }
    }
    std::reverse(ordered_layrs.begin(), ordered_layrs.end());

    std::unordered_map<uint32_t, LayerMeta> layers;
    for (const auto& chunk : ordered_layrs) {
        ProcessLayerChunk(file, chunk, out_canvas, layers);
    }

    for (size_t i = 0; i < out_canvas.LayerCount(); ++i) {
        if (i < ordered_layrs.size() && ordered_layrs[i].layer_id == header.active_layer_id) {
            out_canvas.SetActiveLayerIndex(i);
            break;
        }
    }

    for (const auto& chunk : chunks) {
        if (chunk.fourcc == FourCC::LPIX) {
            auto it = layers.find(chunk.layer_id);
            if (it != layers.end()) {
                ProcessLpixChunk(file, chunk, it->second, out_canvas.Width(), out_canvas.Height());
            }
        } else if (chunk.fourcc == FourCC::FPIX) {
            Layer* active = out_canvas.ActiveLayer();
            if (active) {
                ProcessFpixChunk(file, chunk, *active);
            }
        }
    }

    return Status::Success;
}

} // namespace Draw
