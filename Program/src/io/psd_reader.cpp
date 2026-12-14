#include "psd_reader.hpp"
#include "mapped_file.hpp"
#include "psd_channel_decoder.hpp"
#include "psd_layer_parser.hpp"
#include "../core/logger.hpp"

#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace Draw {

namespace {

constexpr uint16_t kPsdVersion1 = 1;
constexpr size_t kPsdHeaderBytes = 26;
constexpr uint32_t kPsdMinLayerInfoBytes = 2;   // só a contagem de camadas
constexpr size_t kPsdBlockHeaderBytes = 12;     // assinatura + chave + tamanho

bool IsSupportedModeAndDepth(uint16_t color_mode, uint16_t depth) noexcept {
    if (depth != kPsdDepth1 && depth != kPsdDepth8 && depth != kPsdDepth16) {
        return false;
    }
    return color_mode == kPsdModeBitmap || color_mode == kPsdModeGrayscale
        || color_mode == kPsdModeIndexed || color_mode == kPsdModeRgb
        || color_mode == kPsdModeCmyk;
}

// Lê a estrutura "layer info" (contagem, registros e dados dos canais). `info` começa na contagem.
// Falso quando o bloco está truncado ou corrompido: quem chama descarta o que já entrou.
// A opacidade da camada vezes a de preenchimento ("iOpa"), em 0..1.
float PsdEffectiveOpacity(const PsdLayerRecord& rec) noexcept {
    const float max_alpha = static_cast<float>(kPsdMaxAlpha);
    return (static_cast<float>(rec.opacity) / max_alpha) * (static_cast<float>(rec.fill_opacity) / max_alpha);
}

bool LoadPsdLayerInfo(BigEndianCursor lm_cur,
                      uint32_t width,
                      uint32_t height,
                      uint16_t depth,
                      uint16_t color_mode,
                      const std::vector<uint8_t>& palette,
                      Canvas& out_canvas) {
    uint16_t count_u16 = 0;
    if (!lm_cur.U16(count_u16)) {
        return false;
    }
    const int32_t abs_count = std::abs(static_cast<int32_t>(static_cast<int16_t>(count_u16)));
    if (abs_count == 0) {
        return true;
    }

    std::vector<PsdLayerRecord> records(static_cast<size_t>(abs_count));
    for (int32_t i = 0; i < abs_count; ++i) {
        if (!ParsePsdLayerRecord(lm_cur, records[static_cast<size_t>(i)])) {
            return false;
        }
    }

    std::vector<LayerPtr> folder_stack;
    for (const PsdLayerRecord& rec : records) {
        std::unordered_map<int16_t, std::vector<uint8_t>> decoded;
        for (const PsdChannelRef& ch : rec.channels) {
            if (ch.data_length > lm_cur.Remaining()) {
                return false;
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
            folder->SetOpacity(PsdEffectiveOpacity(rec));
            folder->SetVisible(rec.visible);
            folder->SetBlendMode(rec.blend_mode);
            folder->SetCollapsed(rec.section_type == kLsctClosedFolder);
            folder->SetParentFolderId(folder_stack.empty() ? 0 : folder_stack.back()->Id());
            out_canvas.InsertLayer(out_canvas.LayerCount(), folder);
            continue;
        }

        LayerPtr layer = out_canvas.AddLayer(rec.name.empty() ? "Camada" : rec.name);
        layer->SetOpacity(PsdEffectiveOpacity(rec));
        layer->SetVisible(rec.visible);
        layer->SetBlendMode(rec.blend_mode);
        layer->SetClippingGroup(rec.clipping);
        layer->SetLockTransparency(rec.lock_transparency);
        layer->SetParentFolderId(folder_stack.empty() ? 0 : folder_stack.back()->Id());
        WritePsdLayerPixels(*layer, rec, color_mode, decoded, palette,
                            static_cast<int32_t>(width), static_cast<int32_t>(height));
        if (rec.has_mask) {
            auto it_m = decoded.find(kPsdChannelMask);
            const std::vector<uint8_t> empty_mask;
            WritePsdLayerMask(*layer, rec, it_m != decoded.end() ? it_m->second : empty_mask,
                              static_cast<int32_t>(width), static_cast<int32_t>(height));
        }
    }
    return true;
}

// Seção "layer and mask info". 8 bits: as camadas vêm no bloco normal. 16 bits: o Photoshop deixa o
// bloco normal vazio e grava as camadas no bloco adicional "Lr16" (depois da máscara global).
bool LoadPsdLayers(BigEndianCursor lm_cur,
                   uint32_t width,
                   uint32_t height,
                   uint16_t depth,
                   uint16_t color_mode,
                   const std::vector<uint8_t>& palette,
                   Canvas& out_canvas) {
    uint32_t layer_info_len = 0;
    if (!lm_cur.U32(layer_info_len)) {
        return true;   // seção vazia: sem camadas, vale a imagem achatada
    }
    if (layer_info_len > lm_cur.Remaining()) {
        return false;
    }
    if (layer_info_len >= kPsdMinLayerInfoBytes) {
        return LoadPsdLayerInfo(lm_cur.Window(layer_info_len), width, height, depth, color_mode,
                                palette, out_canvas);
    }
    lm_cur.Skip(layer_info_len);

    uint32_t global_mask_len = 0;
    if (!lm_cur.U32(global_mask_len) || !lm_cur.Skip(global_mask_len)) {
        return true;
    }
    while (lm_cur.Remaining() >= kPsdBlockHeaderBytes) {
        uint8_t sig[4]{};
        uint8_t key[4]{};
        uint32_t len = 0;
        if (!lm_cur.Bytes(sig, 4) || !lm_cur.Bytes(key, 4) || !lm_cur.U32(len)) {
            return false;
        }
        if ((!PsdTagEquals(sig, "8BIM") && !PsdTagEquals(sig, "8B64")) || len > lm_cur.Remaining()) {
            return false;
        }
        if (PsdTagEquals(key, "Lr16")) {
            return LoadPsdLayerInfo(lm_cur.Window(len), width, height, depth, color_mode, palette,
                                    out_canvas);
        }
        lm_cur.Skip(len);
    }
    return true;
}

} // namespace

Status PsdReader::LoadFromFile(const std::string& filepath, Canvas& out_canvas) {
    // Mapeado, não copiado: um PSD de vários GB não ocupa o próprio tamanho em RAM antes de decodificar.
    MappedFile file;
    if (!file.Open(filepath)) {
        return Status::IOError;
    }
    if (file.Size() < kPsdHeaderBytes) {
        return Status::CorruptedData;
    }

    BigEndianCursor cur(file.Data(), file.Size());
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
    if (!LoadPsdLayers(lm_cur, width, height, depth, color_mode, palette, out_canvas)) {
        // Camadas pela metade enganam (o documento parece completo): vale a imagem achatada.
        LOG_WARN("IO", "PSD: seção de camadas corrompida; abrindo a imagem achatada");
        out_canvas.ClearLayers();
    }

    if (out_canvas.LayerCount() == 0) {
        std::vector<std::vector<uint8_t>> merged;
        if (!DecodePsdMergedChannels(cur, static_cast<int32_t>(width), static_cast<int32_t>(height),
                                     channels, depth, merged)) {
            return Status::CorruptedData;
        }
        LayerPtr layer = out_canvas.AddLayer("Camada 1");
        WritePsdMergedPixels(*layer, color_mode, merged, palette,
                             static_cast<int32_t>(width), static_cast<int32_t>(height));
    }

    out_canvas.SetActiveLayerIndex(out_canvas.LayerCount() > 0 ? out_canvas.LayerCount() - 1 : 0);
    out_canvas.SetModified(false);
    LOG_INFO("IO", "PSD carregado: {}x{} px, {} camada(s)", width, height, out_canvas.LayerCount());
    return Status::Success;
}

} // namespace Draw
