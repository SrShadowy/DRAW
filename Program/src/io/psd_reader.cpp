#include "psd_reader.hpp"
#include "blend_notes.hpp"
#include "psd_format.hpp"
#include "mapped_file.hpp"
#include "psd_channel_decoder.hpp"
#include "psd_layer_parser.hpp"
#include "solid_fill.hpp"
#include "../core/base/logger.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr uint32_t kPsdMinLayerInfoBytes = 2;   // só a contagem de camadas
constexpr size_t kPsdBlockHeaderBytes = 12;     // assinatura + chave + tamanho

// O que o cabeçalho diz e todas as seções precisam saber.
struct PsdDocumentInfo {
    PsdVariant variant = PsdVariant::Psd;
    uint32_t width = 0;
    uint32_t height = 0;
    uint16_t depth = 0;
    uint16_t color_mode = 0;
    std::vector<uint8_t> palette;
};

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

// Quantos canais de cor o modo usa (ids 0..n-1).
int16_t PsdColorChannelCount(uint16_t color_mode) noexcept {
    if (color_mode == kPsdModeCmyk) {
        return 4;
    }
    return color_mode == kPsdModeRgb ? 3 : 1;
}

// O DRAW usa este canal? Os outros (cor especial, máscara vetorial) nem são descomprimidos: um
// arquivo pequeno poderia trazer dezenas deles, todos retidos até a camada ser escrita.
bool UsesPsdChannel(const PsdLayerRecord& rec, uint16_t color_mode, int16_t id) noexcept {
    if (id == kPsdChannelMask) {
        return rec.has_mask;
    }
    return id == kPsdChannelAlpha || (id >= 0 && id < PsdColorChannelCount(color_mode));
}

using PsdDecodedChannels = std::unordered_map<int16_t, std::vector<uint8_t>>;

// Anota os canais que a camada tem e não puderam ser lidos. Devolve false quando nenhuma cor abriu:
// pintar assim daria um retângulo preto por cima do desenho.
bool NoteDamagedChannels(const PsdLayerRecord& rec, uint16_t color_mode, const PsdDecodedChannels& decoded,
                         DrawLoadReport& report) {
    const int16_t colors = PsdColorChannelCount(color_mode);
    int lost_colors = 0;
    int read_colors = 0;
    bool lost_alpha = false;
    bool lost_mask = false;
    for (const PsdChannelRef& ch : rec.channels) {
        const bool read = decoded.count(ch.id) != 0;
        if (ch.id >= 0 && ch.id < colors) {
            ++(read ? read_colors : lost_colors);
        } else if (ch.id == kPsdChannelAlpha) {
            lost_alpha = !read;
        } else if (ch.id == kPsdChannelMask && rec.has_mask) {
            lost_mask = !read;
        }
    }
    const std::string name = rec.name.empty() ? TranslateUiText("Draw::UiText", "Camada") : rec.name;
    if (lost_colors > 0) {
        report.damaged_items.push_back(name + (read_colors == 0 ? TranslateUiText("Draw::UiText", " (pixels)") : TranslateUiText("Draw::UiText", " (parte das cores)")));
    } else if (lost_alpha) {
        report.damaged_items.push_back(name + TranslateUiText("Draw::UiText", " (transparência)"));
    }
    if (lost_mask) {
        report.damaged_items.push_back(name + TranslateUiText("Draw::UiText", " (máscara)"));
    }
    return lost_colors == 0 || read_colors > 0;
}

void NoteUnsupportedFeature(const std::string& name, const PsdLayerRecord& rec, DrawLoadReport& report) {
    if (rec.unsupported != nullptr) {
        report.unsupported_items.push_back(name + " (" + TranslateUiText("Draw::UiText", rec.unsupported) + ")");
    }
}

bool LoadPsdLayerInfo(BigEndianCursor lm_cur, const PsdDocumentInfo& doc, Canvas& out_canvas, DrawLoadReport& report) {
    const uint16_t color_mode = doc.color_mode;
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
        if (!ParsePsdLayerRecord(lm_cur, records[static_cast<size_t>(i)], doc.variant)) {
            return false;
        }
    }

    const auto read_mask = [&](Layer& layer, const PsdLayerRecord& rec, const PsdDecodedChannels& decoded) {
        if (rec.has_mask && rec.mask_default_color == 0 && !HasRoomForSolidFill(out_canvas, SolidFill::Mask)) {
            report.damaged_items.push_back(layer.Name() + TranslateUiText("Draw::UiText", " (máscara)"));
        } else if (rec.has_mask) {
            const auto it_m = decoded.find(kPsdChannelMask);
            const std::vector<uint8_t> empty_mask;
            WritePsdLayerMask(layer, rec, it_m != decoded.end() ? it_m->second : empty_mask,
                              static_cast<int32_t>(doc.width), static_cast<int32_t>(doc.height));
        }
    };
    std::vector<LayerPtr> folder_stack;
    for (const PsdLayerRecord& rec : records) {
        PsdDecodedChannels decoded;
        for (const PsdChannelRef& ch : rec.channels) {
            if (ch.data_length > lm_cur.Remaining()) {
                return false;
            }
            BigEndianCursor ch_win = lm_cur.Window(ch.data_length);
            lm_cur.Skip(ch.data_length);
            if (!UsesPsdChannel(rec, color_mode, ch.id)) {
                continue;
            }
            const bool is_mask = (ch.id == kPsdChannelMask);
            const int32_t cw = is_mask ? PsdRectSide(rec.mask_left, rec.mask_right) : PsdRectSide(rec.left, rec.right);
            const int32_t ch_h = is_mask ? PsdRectSide(rec.mask_top, rec.mask_bottom) : PsdRectSide(rec.top, rec.bottom);
            std::vector<uint8_t> ch_data;
            const bool empty = (cw <= 0 || ch_h <= 0);   // sem área não há o que ler nem o que perder
            if (empty || DecodePsdLayerChannel(ch_win, cw, ch_h, doc.depth, ch_data, doc.variant)) {
                decoded[ch.id] = std::move(ch_data);
            }
        }

        if (rec.section_type == kLsctBoundingDivider) {
            auto folder = std::make_shared<Layer>(TranslateUiText("Draw::UiText", "Pasta"), LayerType::Folder);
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
            folder->SetName(rec.name.empty() ? TranslateUiText("Draw::UiText", "Pasta") : rec.name);
            folder->SetOpacity(PsdEffectiveOpacity(rec));
            folder->SetVisible(rec.visible);
            const bool isolated = rec.blend_key != "pass";   // "passar através" não tem modo próprio
            folder->SetIsolated(isolated);
            folder->SetBlendMode(MapPsdBlendMode(rec.blend_key).value_or(BlendMode::Normal));
            if (isolated && !MapPsdBlendMode(rec.blend_key)) {
                NoteMissingBlendMode(folder->Name(), rec.blend_key, report);
            }
            folder->SetCollapsed(rec.section_type == kLsctClosedFolder);
            folder->SetBorder(rec.border);
            NoteUnsupportedFeature(folder->Name(), rec, report);
            read_mask(*folder, rec, decoded);
            folder->SetParentFolderId(folder_stack.empty() ? 0 : folder_stack.back()->Id());
            out_canvas.InsertLayer(out_canvas.LayerCount(), folder);
            continue;
        }

        LayerPtr layer = out_canvas.AddLayer(rec.name.empty() ? TranslateUiText("Draw::UiText", "Camada") : rec.name);
        layer->SetOpacity(PsdEffectiveOpacity(rec));
        layer->SetVisible(rec.visible);
        layer->SetBlendMode(MapPsdBlendMode(rec.blend_key).value_or(BlendMode::Normal));
        layer->SetClippingGroup(rec.clipping);
        layer->SetLockTransparency(rec.lock_transparency);
        layer->SetParentFolderId(folder_stack.empty() ? 0 : folder_stack.back()->Id());
        if (!MapPsdBlendMode(rec.blend_key)) {
            NoteMissingBlendMode(layer->Name(), rec.blend_key, report);
        }
        layer->SetBorder(rec.border);
        NoteUnsupportedFeature(layer->Name(), rec, report);
        if (NoteDamagedChannels(rec, color_mode, decoded, report)) {
            WritePsdLayerPixels(*layer, rec, color_mode, decoded, doc.palette,
                                static_cast<int32_t>(doc.width), static_cast<int32_t>(doc.height));
        }
        read_mask(*layer, rec, decoded);
    }
    return true;
}

// Seção "layer and mask info". 8 bits: as camadas vêm no bloco normal. 16 bits: o Photoshop deixa o
// bloco normal vazio e grava as camadas no bloco adicional "Lr16" (depois da máscara global).
bool LoadPsdLayers(BigEndianCursor lm_cur, const PsdDocumentInfo& doc, Canvas& out_canvas, DrawLoadReport& report) {
    uint64_t layer_info_len = 0;
    if (!ReadPsdLength(lm_cur, doc.variant, layer_info_len)) {
        return true;   // seção vazia: sem camadas, vale a imagem achatada
    }
    if (layer_info_len > lm_cur.Remaining()) {
        return false;
    }
    if (layer_info_len >= kPsdMinLayerInfoBytes) {
        return LoadPsdLayerInfo(lm_cur.Window(layer_info_len), doc, out_canvas, report);
    }
    lm_cur.Skip(layer_info_len);

    uint32_t global_mask_len = 0;
    if (!lm_cur.U32(global_mask_len) || !lm_cur.Skip(global_mask_len)) {
        return true;
    }
    while (lm_cur.Remaining() >= kPsdBlockHeaderBytes) {
        uint8_t sig[4]{};
        uint8_t key[4]{};
        uint64_t len = 0;
        if (!lm_cur.Bytes(sig, 4) || !lm_cur.Bytes(key, 4)
            || (!PsdTagEquals(sig, "8BIM") && !PsdTagEquals(sig, "8B64"))
            || !ReadPsdBlockLength(lm_cur, doc.variant, sig, key, len) || len > lm_cur.Remaining()) {
            return false;
        }
        if (PsdTagEquals(key, "Lr16")) {
            return LoadPsdLayerInfo(lm_cur.Window(len), doc, out_canvas, report);
        }
        lm_cur.Skip(len);
    }
    return true;
}

} // namespace

Status PsdReader::LoadFromFile(const std::string& filepath, Canvas& out_canvas, DrawLoadReport* report) {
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
    const bool psb = version == static_cast<uint16_t>(PsdVariant::Psb);
    if ((!psb && version != static_cast<uint16_t>(PsdVariant::Psd)) || !IsSupportedModeAndDepth(color_mode, depth)) {
        return Status::UnsupportedVersion;
    }
    PsdDocumentInfo doc;
    doc.variant = psb ? PsdVariant::Psb : PsdVariant::Psd;
    doc.width = width;
    doc.height = height;
    doc.depth = depth;
    doc.color_mode = color_mode;
    // O PSB vai a 300000 px; o canvas do DRAW, não.
    const size_t max_side = std::min(PsdMaxDimension(doc.variant), static_cast<size_t>(kMaxCanvasDimensionPx));
    if (width == 0 || height == 0 || width > max_side || height > max_side) {
        return Status::InvalidParam;
    }
    if (channels == 0 || channels > kPsdMaxChannels) {
        return Status::CorruptedData;
    }

    uint32_t color_data_len = 0;
    if (!cur.U32(color_data_len) || color_data_len > cur.Remaining()) {
        return Status::CorruptedData;
    }
    if (color_mode == kPsdModeIndexed && color_data_len >= kPsdIndexedPaletteBytes) {
        doc.palette.resize(kPsdIndexedPaletteBytes);
        BigEndianCursor pal_cur = cur.Window(kPsdIndexedPaletteBytes);
        pal_cur.Bytes(doc.palette.data(), kPsdIndexedPaletteBytes);
    }
    cur.Skip(color_data_len);

    uint32_t res_len = 0;
    if (!cur.U32(res_len) || res_len > cur.Remaining()) {
        return Status::CorruptedData;
    }
    const double dpi = ParsePsdResolutionDpi(cur.Window(res_len));
    cur.Skip(res_len);

    uint64_t lm_len = 0;
    if (!ReadPsdLength(cur, doc.variant, lm_len) || lm_len > cur.Remaining()) {
        return Status::CorruptedData;
    }
    BigEndianCursor lm_cur = cur.Window(lm_len);
    cur.Skip(lm_len);

    out_canvas = Canvas(static_cast<int32_t>(width), static_cast<int32_t>(height), dpi);
    out_canvas.ClearLayers();
    DrawLoadReport found;
    if (!LoadPsdLayers(lm_cur, doc, out_canvas, found)) {
        // Camadas pela metade enganam (o documento parece completo): vale a imagem achatada.
        LOG_WARN("IO", "PSD: seção de camadas corrompida; abrindo a imagem achatada");
        out_canvas.ClearLayers();
        found = {};
        found.damaged_items.push_back(TranslateUiText("Draw::UiText", "As camadas do arquivo (o desenho abriu numa camada só)"));
    }

    if (out_canvas.LayerCount() == 0) {
        std::vector<std::vector<uint8_t>> merged;
        if (!DecodePsdMergedChannels(cur, static_cast<int32_t>(width), static_cast<int32_t>(height),
                                     channels, depth, merged, doc.variant)) {
            return Status::CorruptedData;
        }
        LayerPtr layer = out_canvas.AddLayer(TranslateUiText("Draw::UiText", "Camada 1"));
        WritePsdMergedPixels(*layer, color_mode, merged, doc.palette,
                             static_cast<int32_t>(width), static_cast<int32_t>(height));
    }

    out_canvas.SetActiveLayerIndex(out_canvas.LayerCount() > 0 ? out_canvas.LayerCount() - 1 : 0);
    out_canvas.SetModified(false);
    if (!found.damaged_items.empty()) {
        LOG_WARN("IO", "PSD danificado: {} item(ns) ilegível(is): {}", found.damaged_items.size(), filepath);
    }
    if (report != nullptr) {
        *report = std::move(found);
    }
    LOG_INFO("IO", "PSD carregado: {}x{} px, {} camada(s)", width, height, out_canvas.LayerCount());
    return Status::Success;
}

} // namespace Draw
