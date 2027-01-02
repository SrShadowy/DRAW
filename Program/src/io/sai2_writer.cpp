#include "sai2_writer.hpp"
#include "sai2_header.hpp"
#include "sai2_dpcm_codec.hpp"
#include "chunk_tags.hpp"
#include "atomic_file.hpp"
#include "../core/base/ui_text_mark.hpp"
#include "../core/canvas/canvas_grid_ops.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

namespace Draw {

namespace {

uint32_t MapBlendModeToFourCC(BlendMode mode) noexcept {
    switch (mode) {
        case BlendMode::Multiply:
            return FourCC::MULT;
        case BlendMode::Screen:
            return FourCC::SCRN;
        case BlendMode::Overlay:
            return FourCC::OVER;
        case BlendMode::Luminosity:
            return FourCC::LUMI;
        case BlendMode::Shade:
            return FourCC::SHAD;
        default:
            return FourCC::NORM;
    }
}

void WriteLayerMetadataChunk(
    std::ofstream& file,
    const Layer* layer,
    size_t canvas_layer_idx,
    int32_t tw,
    int32_t th
) {
    const uint32_t lid = static_cast<uint32_t>(canvas_layer_idx + 2);
    const uint32_t prev_id = (canvas_layer_idx == 0) ? 1 : static_cast<uint32_t>(canvas_layer_idx + 1);
    const uint32_t blend_fcc = layer ? MapBlendModeToFourCC(layer->Mode()) : FourCC::NORM;

    Sai2LayerHeader lh{};
    lh.fourcc = FourCC::LAYR;
    lh.layer_id = lid;
    lh.prev_id = prev_id;
    lh.layer_type = FourCC::NORM;
    lh.tile_w = tw;
    lh.tile_h = th;
    lh.blend_mode = blend_fcc;
    lh.opacity = static_cast<uint32_t>(std::clamp(layer ? layer->Opacity() * 100.0f : 100.0f, 0.0f, 100.0f));
    lh.flags = (layer && layer->IsVisible()) ? Sai2Codec::kSaiVisibleFlagHigh : 0u;
    file.write(reinterpret_cast<const char*>(&lh), sizeof(lh));

    const std::string name = layer ? layer->Name() : (TranslateUiText("Draw::UiText", "Camada ") + std::to_string(canvas_layer_idx + 1));
    const uint16_t wlen = static_cast<uint16_t>(name.size());
    const uint32_t sub_fcc = FourCC::NAME;
    const uint32_t sub_len = 2 + static_cast<uint32_t>(wlen) * 2;
    file.write(reinterpret_cast<const char*>(&sub_fcc), 4);
    file.write(reinterpret_cast<const char*>(&sub_len), 4);
    file.write(reinterpret_cast<const char*>(&wlen), 2);
    for (char c : name) {
        const char16_t wc = static_cast<char16_t>(static_cast<uint8_t>(c));
        file.write(reinterpret_cast<const char*>(&wc), 2);
    }

    const uint32_t pad = (4 - (sub_len % 4)) % 4;
    if (pad > 0) {
        const char pad_zeros[4] = {};
        file.write(pad_zeros, pad);
    }

    const uint32_t terminator = 0;
    file.write(reinterpret_cast<const char*>(&terminator), 4);
}

bool SampleSubTile32x32(
    const Layer* layer,
    int rx,
    int ry,
    int32_t w,
    int32_t h,
    Color32 out_tile[Sai2Codec::kSaiSubTileSize][Sai2Codec::kSaiSubTileSize]
) {
    // Um subtile SAI de 32x32 nunca cruza a borda de um Tile: basta um lookup por subtile.
    static_assert(Tile::SIZE % Sai2Codec::kSaiSubTileSize == 0,
                  "subtile SAI precisa caber inteiro num Tile");

    bool has_pixel = false;
    if (!layer) {
        return false;
    }

    const int32_t origin_x = rx * Sai2Codec::kSaiSubTileSize;
    const int32_t origin_y = ry * Sai2Codec::kSaiSubTileSize;
    const Tile* t = layer->Grid().GetTile(origin_x / Tile::SIZE, origin_y / Tile::SIZE);
    if (!t) return false;

    for (int py = 0; py < Sai2Codec::kSaiSubTileSize; ++py) {
        const int32_t gy = origin_y + py;
        if (gy >= h) {
            continue;
        }
        const int32_t ly = gy % Tile::SIZE;

        for (int px = 0; px < Sai2Codec::kSaiSubTileSize; ++px) {
            const int32_t gx = origin_x + px;
            if (gx >= w) {
                continue;
            }
            Color32 c = t->GetPixel(gx % Tile::SIZE, ly);
            if (c.a == 0) {
                c = Color32(0, 0, 0, 0);
            } else {
                has_pixel = true;
            }
            out_tile[py][px] = c;
        }
    }

    return has_pixel;
}

// As máscaras que escondem pixels desta camada: a dela e as das pastas em volta.
std::vector<const SparseGrid*> HidingMasks(const Canvas& canvas, const Layer* layer) {
    std::vector<const SparseGrid*> masks;
    for (size_t depth = 0; layer && depth < canvas.LayerCount(); ++depth) {
        if (layer->MaskHides()) {
            masks.push_back(&layer->MaskGrid());
        }
        layer = canvas.FindLayerById(layer->ParentFolderId());
    }
    return masks;
}

// O .sai2 sai sem máscara separada: o que ela esconde é apagado do subtile. Devolve se sobrou pixel.
bool HideSubTile(
    const std::vector<const SparseGrid*>& masks,
    int rx,
    int ry,
    Color32 tile[Sai2Codec::kSaiSubTileSize][Sai2Codec::kSaiSubTileSize]
) {
    const int32_t origin_x = rx * Sai2Codec::kSaiSubTileSize;
    const int32_t origin_y = ry * Sai2Codec::kSaiSubTileSize;
    for (const SparseGrid* mask : masks) {
        const Tile* hidden = mask->GetTile(origin_x / Tile::SIZE, origin_y / Tile::SIZE);
        if (!hidden) {
            continue;
        }
        for (int py = 0; py < Sai2Codec::kSaiSubTileSize; ++py) {
            const Color32* row = hidden->Data() + (origin_y % Tile::SIZE + py) * Tile::SIZE + origin_x % Tile::SIZE;
            for (int px = 0; px < Sai2Codec::kSaiSubTileSize; ++px) {
                tile[py][px].a = MaskedAlpha(tile[py][px].a, row[px].a);
            }
        }
    }

    bool has_pixel = false;
    for (int py = 0; py < Sai2Codec::kSaiSubTileSize; ++py) {
        for (int px = 0; px < Sai2Codec::kSaiSubTileSize; ++px) {
            if (tile[py][px].a == 0) {
                tile[py][px] = Color32(0, 0, 0, 0);
            } else {
                has_pixel = true;
            }
        }
    }
    return has_pixel;
}

std::vector<uint8_t> EncodeLpixRow(
    const Layer* layer,
    const std::vector<const SparseGrid*>& masks,
    int ry,
    int tw,
    int32_t w,
    int32_t h
) {
    std::vector<uint8_t> row_bytes;
    int run_empty = 0;
    int run_start_x = 0;

    auto flush_empty = [&]() {
        if (run_empty > 0) {
            row_bytes.push_back(Sai2Codec::kLpixRowMarker);
            row_bytes.push_back(static_cast<uint8_t>(run_start_x & 0x0F));
            const uint16_t count_minus_1 = static_cast<uint16_t>(run_empty - 1);
            row_bytes.push_back(static_cast<uint8_t>(count_minus_1 & 0xFF));
            row_bytes.push_back(static_cast<uint8_t>((count_minus_1 >> 8) & 0xFF));
            run_empty = 0;
        }
    };

    for (int rx = 0; rx < tw; ++rx) {
        Color32 tile_32[Sai2Codec::kSaiSubTileSize][Sai2Codec::kSaiSubTileSize] = {};
        if (!SampleSubTile32x32(layer, rx, ry, w, h, tile_32) || (!masks.empty() && !HideSubTile(masks, rx, ry, tile_32))) {
            if (run_empty == 0) {
                run_start_x = rx;
            }
            ++run_empty;
            continue;
        }

        flush_empty();
        const std::vector<uint8_t> comp = Sai2Codec::EncodeTileDPCM(tile_32);
        row_bytes.push_back(Sai2Codec::kLpixRowMarker);
        row_bytes.push_back(static_cast<uint8_t>(Sai2Codec::kLpixOpCompressedTile | (rx & 0x0F)));
        const uint16_t clen = static_cast<uint16_t>(comp.size());
        row_bytes.push_back(static_cast<uint8_t>(clen & 0xFF));
        row_bytes.push_back(static_cast<uint8_t>((clen >> 8) & 0xFF));
        row_bytes.insert(row_bytes.end(), comp.begin(), comp.end());
    }

    flush_empty();
    row_bytes.push_back(Sai2Codec::kLpixRowMarker);
    row_bytes.push_back(static_cast<uint8_t>(Sai2Codec::kLpixOpRowEnd | (tw & 0x0F)));
    return row_bytes;
}

void WriteLayerPixelsChunk(
    std::ofstream& file,
    const Layer* layer,
    const std::vector<const SparseGrid*>& masks,
    int32_t tw,
    int32_t th,
    int32_t w,
    int32_t h
) {
    const uint32_t dpcm_sig = FourCC::DPCM;
    file.write(reinterpret_cast<const char*>(&dpcm_sig), 4);

    std::vector<std::vector<uint8_t>> row_data(static_cast<size_t>(th));
    std::vector<uint32_t> row_sizes(static_cast<size_t>(th));
    for (int ry = 0; ry < th; ++ry) {
        row_data[static_cast<size_t>(ry)] = EncodeLpixRow(layer, masks, ry, tw, w, h);
        row_sizes[static_cast<size_t>(ry)] = static_cast<uint32_t>(row_data[static_cast<size_t>(ry)].size());
    }

    file.write(reinterpret_cast<const char*>(row_sizes.data()), static_cast<std::streamsize>(th) * 4);
    for (int ry = 0; ry < th; ++ry) {
        const auto& r = row_data[static_cast<size_t>(ry)];
        file.write(reinterpret_cast<const char*>(r.data()), static_cast<std::streamsize>(r.size()));
    }

    const uint64_t cur_pos = static_cast<uint64_t>(file.tellp());
    const uint64_t pad = (4 - (cur_pos % 4)) % 4;
    if (pad > 0) {
        const char zeros[4] = {};
        file.write(zeros, pad);
    }
}

} // namespace

Sai2CompatibilityReport Sai2Writer::CheckCompatibility(const Canvas& canvas) {
    Sai2CompatibilityReport report;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer) {
            continue;
        }

        if (layer->Type() == LayerType::Folder) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Pasta '") + layer->Name() + TranslateUiText("Draw::UiText", "': Estrutura de pastas não é suportada na exportação .sai2."));
        }
        if (layer->IsLinework()) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + TranslateUiText("Draw::UiText", "': Linework (traços vetoriais editáveis) não é representável no .sai2; a exportação manterá apenas os pixels achatados. Salve em .draw para preservar a edição vetorial."));
        }
        if (layer->IsClippingGroup()) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + TranslateUiText("Draw::UiText", "': Grupo de recorte (Clipping Mask) não é suportado pelo formato .sai2."));
        }
        if (layer->HasMask()) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + (layer->MaskHides()
                ? TranslateUiText("Draw::UiText", "': A máscara sai aplicada: o que ela esconde é apagado no .sai2, e lá não dá mais para editá-la.")
                : TranslateUiText("Draw::UiText", "': A máscara desativada não é guardada no .sai2.")));
        }
        if (layer->Mode() != BlendMode::Normal) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + TranslateUiText("Draw::UiText", "': Modo de mesclagem diferente de Normal pode sofrer divergência ou perda de propriedades no .sai2."));
        }
    }
    return report;
}

Status Sai2Writer::SaveToFile(const std::string& filepath, const Canvas& canvas) {
    AtomicFileWriter writer(filepath);
    if (!writer.IsOpen()) {
        return Status::IOError;
    }

    const int32_t w = canvas.Width();
    const int32_t h = canvas.Height();
    const int32_t tw = (w + Sai2Codec::kSaiSubTileSize - 1) / Sai2Codec::kSaiSubTileSize;
    const int32_t th = (h + Sai2Codec::kSaiSubTileSize - 1) / Sai2Codec::kSaiSubTileSize;
    const size_t layer_cnt = canvas.LayerCount();
    if (layer_cnt == 0) {
        return Status::InvalidParam;
    }

    Sai2FileHeader header{};
    std::memcpy(header.magic, "SAI-CANVAS-TYPE0", 16);
    header.width = static_cast<uint32_t>(w);
    header.height = static_cast<uint32_t>(h);
    header.resolution_scaled = static_cast<uint32_t>(canvas.DPI() * 65536.0);
    header.chunk_count = static_cast<uint32_t>(layer_cnt * 2);
    header.active_layer_id = static_cast<uint32_t>(canvas.ActiveLayerIndex() + 2);
    header.bg_color = 0xFF808080u;
    header.bg_mode = FourCC::NORM;

    auto& file = writer.Stream();
    file.write(reinterpret_cast<const char*>(&header), sizeof(header));

    std::vector<Sai2IndexEntry> index_table(header.chunk_count);
    const uint64_t index_table_pos = sizeof(Sai2FileHeader);
    const uint64_t body_start_pos = index_table_pos + header.chunk_count * sizeof(Sai2IndexEntry);
    file.seekp(static_cast<std::streamoff>(body_start_pos), std::ios::beg);

    for (size_t idx = 0; idx < layer_cnt; ++idx) {
        const size_t i = layer_cnt - 1 - idx;
        const Layer* layer = canvas.GetLayer(i);
        const uint32_t lid = static_cast<uint32_t>(i + 2);
        index_table[idx] = {FourCC::LAYR, lid, static_cast<uint64_t>(file.tellp())};
        WriteLayerMetadataChunk(file, layer, i, tw, th);
    }

    for (size_t idx = 0; idx < layer_cnt; ++idx) {
        const size_t i = layer_cnt - 1 - idx;
        const Layer* layer = canvas.GetLayer(i);
        const uint32_t lid = static_cast<uint32_t>(i + 2);
        index_table[layer_cnt + idx] = {FourCC::LPIX, lid, static_cast<uint64_t>(file.tellp())};
        WriteLayerPixelsChunk(file, layer, HidingMasks(canvas, layer), tw, th, w, h);
    }

    file.seekp(static_cast<std::streamoff>(index_table_pos), std::ios::beg);
    file.write(reinterpret_cast<const char*>(index_table.data()), index_table.size() * sizeof(Sai2IndexEntry));

    if (!file.good()) {
        writer.Abort();
        return Status::IOError;
    }

    return writer.Commit();
}

} // namespace Draw
