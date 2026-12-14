#include "psd_reader.hpp"
#include "psd_channel_decoder.hpp"
#include "psd_layer_parser.hpp"
#include "../core/logger.hpp"

#include <cstdlib>
#include <fstream>
#include <unordered_map>
#include <vector>

namespace Draw {

namespace {

constexpr uint16_t kPsdVersion1 = 1;
constexpr size_t kPsdHeaderBytes = 26;
constexpr size_t kPsdMaxFileBytes = 512u * 1024u * 1024u;

bool IsSupportedModeAndDepth(uint16_t color_mode, uint16_t depth) noexcept {
    if (depth != kPsdDepth1 && depth != kPsdDepth8 && depth != kPsdDepth16) {
        return false;
    }
    return color_mode == kPsdModeBitmap || color_mode == kPsdModeGrayscale
        || color_mode == kPsdModeIndexed || color_mode == kPsdModeRgb
        || color_mode == kPsdModeCmyk;
}

void LoadPsdLayers(BigEndianCursor& lm_cur,
                   uint32_t lm_len,
                   uint32_t width,
                   uint32_t height,
                   uint16_t depth,
                   uint16_t color_mode,
                   const std::vector<uint8_t>& palette,
                   Canvas& out_canvas) {
    if (lm_len < 6) {
        return;
    }
    uint32_t layer_info_len = 0;
    uint16_t count_u16 = 0;
    if (!lm_cur.U32(layer_info_len) || layer_info_len < 2 || layer_info_len > lm_cur.Remaining()
        || !lm_cur.U16(count_u16)) {
        return;
    }
    const int32_t abs_count = std::abs(static_cast<int32_t>(static_cast<int16_t>(count_u16)));
    if (abs_count == 0) {
        return;
    }

    std::vector<PsdLayerRecord> records(static_cast<size_t>(abs_count));
    for (int32_t i = 0; i < abs_count; ++i) {
        if (!ParsePsdLayerRecord(lm_cur, records[static_cast<size_t>(i)])) {
            return;
        }
    }

    std::vector<LayerPtr> folder_stack;
    for (const PsdLayerRecord& rec : records) {
        std::unordered_map<int16_t, std::vector<uint8_t>> decoded;
        for (const PsdChannelRef& ch : rec.channels) {
            if (ch.data_length > lm_cur.Remaining()) {
                return;
            }
            BigEndianCursor ch_win = lm_cur.Window(ch.data_length);
            lm_cur.Skip(ch.data_length);
            const bool is_mask = (ch.id == kPsdChannelMask);
            const int32_t cw = is_mask ? (rec.mask_right - rec.mask_left) : (rec.right - rec.left);
            const int32_t ch_h = is_mask ? (rec.mask_bottom - rec.mask_top) : (rec.bottom - rec.top);
            std::vector<uint8_t> ch_data;
            if (ch.data_length >= 2 && DecodePsdLayerChannel(ch_win, cw, ch_h, depth, ch_data)) {
                decoded[ch.id] = std::move(ch_data);
            }
        }

        if (rec.section_type == kLsctBoundingDivider) {
            auto folder = std::make_shared<Layer>("Pasta", LayerType::Folder);
            folder->SetId(out_canvas.NextLayerId());
            folder_stack.push_back(std::move(folder));
            continue;
        }
        if (rec.section_type == kLsctOpenFolder || rec.section_type == kLsctClosedFolder) {
            LayerPtr folder = folder_stack.empty()
                ? std::make_shared<Layer>(rec.name, LayerType::Folder)
                : folder_stack.back();
            if (!folder_stack.empty()) {
                folder_stack.pop_back();
            } else {
                folder->SetId(out_canvas.NextLayerId());
            }
            folder->SetName(rec.name.empty() ? "Pasta" : rec.name);
            folder->SetOpacity(static_cast<float>(rec.opacity) / static_cast<float>(kPsdMaxAlpha));
            folder->SetVisible(rec.visible);
            folder->SetBlendMode(rec.blend_mode);
            folder->SetCollapsed(rec.section_type == kLsctClosedFolder);
            folder->SetParentFolderId(folder_stack.empty() ? 0 : folder_stack.back()->Id());
            out_canvas.InsertLayer(out_canvas.LayerCount(), folder);
            continue;
        }

        LayerPtr layer = out_canvas.AddLayer(rec.name.empty() ? "Camada" : rec.name);
        layer->SetOpacity(static_cast<float>(rec.opacity) / static_cast<float>(kPsdMaxAlpha));
        layer->SetVisible(rec.visible);
        layer->SetBlendMode(rec.blend_mode);
        layer->SetClippingGroup(rec.clipping);
        layer->SetLockTransparency(rec.lock_transparency);
        layer->SetParentFolderId(folder_stack.empty() ? 0 : folder_stack.back()->Id());
        WritePsdLayerPixels(*layer, rec, color_mode, decoded, palette);
        if (rec.has_mask) {
            auto it_m = decoded.find(kPsdChannelMask);
            const std::vector<uint8_t> empty_mask;
            WritePsdLayerMask(*layer, rec, it_m != decoded.end() ? it_m->second : empty_mask,
                              static_cast<int32_t>(width), static_cast<int32_t>(height));
        }
    }
}

} // namespace

Status PsdReader::LoadFromFile(const std::string& filepath, Canvas& out_canvas) {
    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return Status::IOError;
    }
    const std::streamsize file_size = file.tellg();
    if (file_size < static_cast<std::streamsize>(kPsdHeaderBytes)
        || static_cast<size_t>(file_size) > kPsdMaxFileBytes) {
        return Status::CorruptedData;
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(file_size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), file_size)) {
        return Status::IOError;
    }

    BigEndianCursor cur(bytes.data(), bytes.size());
    uint8_t sig[4]{};
    uint16_t version = 0;
    uint16_t channels = 0;
    uint32_t height = 0;
    uint32_t width = 0;
    uint16_t depth = 0;
    uint16_t color_mode = 0;
    if (!cur.Bytes(sig, 4) || !PsdTagEquals(sig, "8BPS") || !cur.U16(version)
        || !cur.Skip(6) || !cur.U16(channels) || !cur.U32(height) || !cur.U32(width)
        || !cur.U16(depth) || !cur.U16(color_mode)) {
        return Status::CorruptedData;
    }
    if (version != kPsdVersion1 || !IsSupportedModeAndDepth(color_mode, depth)) {
        return Status::UnsupportedVersion;
    }
    if (width == 0 || height == 0 || width > static_cast<uint32_t>(kMaxCanvasDimensionPx)
        || height > static_cast<uint32_t>(kMaxCanvasDimensionPx)) {
        return Status::InvalidParam;
    }

    uint32_t color_data_len = 0;
    if (!cur.U32(color_data_len) || color_data_len > cur.Remaining()) {
        return Status::CorruptedData;
    }
    std::vector<uint8_t> palette;
    if (color_mode == kPsdModeIndexed && color_data_len >= kPsdIndexedPaletteBytes) {
        palette.resize(kPsdIndexedPaletteBytes);
        BigEndianCursor pal_cur = cur.Window(kPsdIndexedPaletteBytes);
        pal_cur.Bytes(palette.data(), kPsdIndexedPaletteBytes);
    }
    cur.Skip(color_data_len);

    uint32_t res_len = 0;
    if (!cur.U32(res_len) || res_len > cur.Remaining()) {
        return Status::CorruptedData;
    }
    const double dpi = ParsePsdResolutionDpi(cur.Window(res_len));
    cur.Skip(res_len);

    uint32_t lm_len = 0;
    if (!cur.U32(lm_len) || lm_len > cur.Remaining()) {
        return Status::CorruptedData;
    }
    BigEndianCursor lm_cur = cur.Window(lm_len);
    cur.Skip(lm_len);

    out_canvas = Canvas(static_cast<int32_t>(width), static_cast<int32_t>(height), dpi);
    out_canvas.ClearLayers();
    LoadPsdLayers(lm_cur, lm_len, width, height, depth, color_mode, palette, out_canvas);

    if (out_canvas.LayerCount() == 0) {
        std::vector<std::vector<uint8_t>> merged;
        if (!DecodePsdMergedChannels(cur, static_cast<int32_t>(width), static_cast<int32_t>(height),
                                     channels, depth, merged)) {
            return Status::CorruptedData;
        }
        LayerPtr layer = out_canvas.AddLayer("Camada 1");
        const auto* ch0 = merged.size() > 0 ? &merged[0] : nullptr;
        const auto* ch1 = merged.size() > 1 ? &merged[1] : nullptr;
        const auto* ch2 = merged.size() > 2 ? &merged[2] : nullptr;
        const auto* ch3 = merged.size() > 3 ? &merged[3] : nullptr;
        const auto* alpha = (color_mode == kPsdModeRgb && merged.size() >= 4) ? &merged[3]
                          : ((color_mode == kPsdModeGrayscale && merged.size() >= 2) ? &merged[1] : nullptr);
        for (uint32_t y = 0; y < height; ++y) {
            for (uint32_t x = 0; x < width; ++x) {
                const size_t idx = static_cast<size_t>(y) * width + x;
                const Color32 px = PsdPixelFromChannels(color_mode, ch0, ch1, ch2, ch3, alpha, palette, idx);
                if (px.a > 0) {
                    layer->Grid().SetPixel(static_cast<int32_t>(x), static_cast<int32_t>(y), px);
                }
            }
        }
        layer->Grid().PruneEmptyTiles();
    }

    out_canvas.SetActiveLayerIndex(out_canvas.LayerCount() > 0 ? out_canvas.LayerCount() - 1 : 0);
    out_canvas.SetModified(false);
    LOG_INFO("IO", "PSD carregado: {}x{} px, {} camada(s)", width, height, out_canvas.LayerCount());
    return Status::Success;
}

} // namespace Draw
