#include "psd_layer_parser.hpp"
#include "psd_layer_features.hpp"
#include "grid_row_writer.hpp"
#include "psd_format.hpp"
#include "psd_channel_decoder.hpp"
#include "solid_fill.hpp"
#include "utf16_text.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace Draw {

namespace {

constexpr double kPsdDefaultDpi = 300;
constexpr size_t kIndexedPaletteEntries = 256;
constexpr Color32 kPsdMaskHidden(0, 0, 0, kPsdMaxAlpha);

// Blocos com tamanho de 8 bytes no PSB, pela especificação.
constexpr const char* kPsbWideBlocks[] = {
    "LMsk", "Lr16", "Lr32", "Layr", "Mt16", "Mt32", "Mtrn", "Alph", "FMsk", "lnk2", "FEid", "FXid", "PxSD",
};

void ParseAdditionalLayerInfo(BigEndianCursor& extra, PsdLayerRecord& rec, PsdVariant variant) {
    while (extra.Remaining() >= 12) {
        uint8_t sig[4]{};
        uint8_t key[4]{};
        uint64_t len = 0;
        if (!extra.Bytes(sig, 4) || !extra.Bytes(key, 4)
            || (!PsdTagEquals(sig, "8BIM") && !PsdTagEquals(sig, "8B64"))
            || !ReadPsdBlockLength(extra, variant, sig, key, len)) {
            break;
        }
        if (len > extra.Remaining()) {
            break;
        }
        BigEndianCursor block = extra.Window(len);
        if (PsdTagEquals(key, "luni") && len >= 4) {
            uint32_t char_count = 0;
            if (block.U32(char_count) && char_count <= block.Remaining() / 2u) {
                std::vector<uint16_t> units(char_count);
                for (uint32_t i = 0; i < char_count; ++i) {
                    block.U16(units[i]);
                }
                std::string utf8 = Utf16ToUtf8(units);
                if (!utf8.empty()) {
                    rec.name = std::move(utf8);
                }
            }
        } else if ((PsdTagEquals(key, "lsct") || PsdTagEquals(key, "lsdk")) && len >= 4) {
            uint8_t folder_sig[4]{};
            uint8_t folder_key[4]{};
            if (block.U32(rec.section_type) && block.Bytes(folder_sig, 4) && PsdTagEquals(folder_sig, "8BIM")
                && block.Bytes(folder_key, 4)) {
                rec.blend_key.assign(folder_key, folder_key + 4);   // o modo que vale para a pasta
            }
        } else if (PsdTagEquals(key, "iOpa") && len >= 1) {
            block.U8(rec.fill_opacity);
        } else if (const char* feature = PsdUnsupportedFeature(key, block, rec.border)) {
            rec.unsupported = feature;
        }

        const size_t pad4 = (4u - (len % 4u)) % 4u;
        size_t advance = static_cast<size_t>(len);
        if (pad4 > 0 && extra.Remaining() >= advance + pad4) {
            bool use_pad4 = true;
            if (len % 4u == 2u && extra.Remaining() >= advance + 4u) {
                BigEndianCursor peek = extra.Window(advance + 4u);
                peek.Skip(advance);
                uint8_t next_sig[4]{};
                if (peek.Bytes(next_sig, 4) && PsdTagEquals(next_sig, "8BIM")) {
                    use_pad4 = false;
                }
            }
            if (use_pad4) {
                advance += pad4;
            }
        }
        extra.Skip(advance);
    }
}

} // namespace

std::optional<BlendMode> MapPsdBlendMode(std::string_view key) noexcept {
    if (key == "norm" || key == "pass") return BlendMode::Normal;
    if (key == "mul ") return BlendMode::Multiply;
    if (key == "scrn") return BlendMode::Screen;
    if (key == "over") return BlendMode::Overlay;
    if (key == "dark") return BlendMode::Darken;
    if (key == "lite") return BlendMode::Lighten;
    if (key == "div ") return BlendMode::ColorDodge;
    if (key == "idiv") return BlendMode::ColorBurn;
    if (key == "hLit") return BlendMode::HardLight;
    if (key == "sLit") return BlendMode::SoftLight;
    if (key == "diff") return BlendMode::Difference;
    if (key == "colr") return BlendMode::Color;
    // O `Luminosity` do DRAW é Adição (d + s): é a Subexposição linear ("lddg") do Photoshop. A
    // Luminosidade do Photoshop ("lum ") troca só o brilho: é a `Luminance` daqui.
    if (key == "lddg") return BlendMode::Luminosity;
    if (key == "lbrn") return BlendMode::Shade;
    if (key == "lLit") return BlendMode::LinearLight;
    if (key == "hue ") return BlendMode::Hue;
    if (key == "sat ") return BlendMode::Saturation;
    if (key == "lum ") return BlendMode::Luminance;
    if (key == "dkCl") return BlendMode::DarkerColor;
    if (key == "lgCl") return BlendMode::LighterColor;
    if (key == "smud") return BlendMode::Exclusion;
    if (key == "vLit") return BlendMode::VividLight;
    if (key == "pLit") return BlendMode::PinLight;
    if (key == "hMix") return BlendMode::HardMix;
    if (key == "fsub") return BlendMode::Subtract;
    if (key == "fdiv") return BlendMode::Divide;
    if (key == "diss") return BlendMode::Dissolve;
    return std::nullopt;
}

bool ReadPsdLength(BigEndianCursor& cur, PsdVariant variant, uint64_t& out) noexcept {
    if (variant == PsdVariant::Psb) {
        return cur.U64(out);
    }
    uint32_t narrow = 0;
    const bool read = cur.U32(narrow);
    out = narrow;
    return read;
}

bool ReadPsdBlockLength(BigEndianCursor& cur, PsdVariant variant, const uint8_t sig[4], const uint8_t key[4],
                        uint64_t& out) noexcept {
    const bool wide = PsdTagEquals(sig, "8B64") ||
        std::any_of(std::begin(kPsbWideBlocks), std::end(kPsbWideBlocks),
                    [key](const char* name) { return PsdTagEquals(key, name); });
    return ReadPsdLength(cur, wide ? variant : PsdVariant::Psd, out);
}

bool PsdTagEquals(const uint8_t tag[4], const char* lit) noexcept {
    return std::memcmp(tag, lit, 4) == 0;
}

double ParsePsdResolutionDpi(BigEndianCursor res_cur) {
    double dpi = kPsdDefaultDpi;
    while (res_cur.Remaining() >= 12) {
        uint8_t sig[4]{};
        uint16_t res_id = 0;
        uint8_t name_len = 0;
        if (!res_cur.Bytes(sig, 4) || !PsdTagEquals(sig, "8BIM")
            || !res_cur.U16(res_id) || !res_cur.U8(name_len)) {
            break;
        }
        const size_t name_pad = ((1u + name_len) % 2u != 0) ? 1u : 0u;
        if (!res_cur.Skip(static_cast<size_t>(name_len) + name_pad)) {
            break;
        }
        uint32_t data_len = 0;
        if (!res_cur.U32(data_len) || data_len > res_cur.Remaining()) {
            break;
        }
        if (res_id == kPsdResourceResolution && data_len >= 4) {
            BigEndianCursor win = res_cur.Window(data_len);
            uint32_t h_res_fixed = 0;
            if (win.U32(h_res_fixed) && h_res_fixed > 0) {
                const double parsed = static_cast<double>(h_res_fixed) / kPsdDpiFixedScale;
                if (std::isfinite(parsed) && parsed >= kMinCanvasDpi && parsed <= kMaxCanvasDpi) {
                    dpi = parsed;
                }
            }
        }
        const size_t pad = (data_len % 2u != 0) ? 1u : 0u;
        if (!res_cur.Skip(static_cast<size_t>(data_len) + pad)) {
            break;
        }
    }
    return dpi;
}

bool ParsePsdLayerRecord(BigEndianCursor& cur, PsdLayerRecord& rec, PsdVariant variant) {
    uint16_t num_channels = 0;
    if (!cur.I32(rec.top) || !cur.I32(rec.left) || !cur.I32(rec.bottom) || !cur.I32(rec.right)
        || !cur.U16(num_channels)) {
        return false;
    }
    rec.channels.resize(num_channels);
    for (uint16_t c = 0; c < num_channels; ++c) {
        uint16_t cid_u16 = 0;
        if (!cur.U16(cid_u16) || !ReadPsdLength(cur, variant, rec.channels[c].data_length)) {
            return false;
        }
        rec.channels[c].id = static_cast<int16_t>(cid_u16);
    }

    uint8_t sig[4]{};
    uint8_t blend_key[4]{};
    uint8_t clipping = 0;
    uint8_t flags = 0;
    uint8_t filler = 0;
    uint32_t extra_len = 0;
    if (!cur.Bytes(sig, 4) || !PsdTagEquals(sig, "8BIM") || !cur.Bytes(blend_key, 4)
        || !cur.U8(rec.opacity) || !cur.U8(clipping) || !cur.U8(flags) || !cur.U8(filler)
        || !cur.U32(extra_len) || extra_len > cur.Remaining()) {
        return false;
    }
    rec.blend_key.assign(blend_key, blend_key + 4);
    rec.clipping = (clipping != 0);
    rec.visible = (flags & kPsdFlagHidden) == 0;
    rec.lock_transparency = (flags & kPsdFlagTransparencyProtected) != 0;

    BigEndianCursor extra = cur.Window(extra_len);
    if (!cur.Skip(extra_len)) {
        return false;
    }

    uint32_t mask_len = 0;
    if (!extra.U32(mask_len) || mask_len > extra.Remaining()) {
        return false;
    }
    if (mask_len >= 20) {
        BigEndianCursor mask_cur = extra.Window(mask_len);
        uint8_t mask_flags = 0;
        if (mask_cur.I32(rec.mask_top) && mask_cur.I32(rec.mask_left)
            && mask_cur.I32(rec.mask_bottom) && mask_cur.I32(rec.mask_right)
            && mask_cur.U8(rec.mask_default_color) && mask_cur.U8(mask_flags)) {
            rec.has_mask = true;
            rec.mask_disabled = (mask_flags & kPsdMaskFlagDisabled) != 0;
        }
    }
    if (!extra.Skip(mask_len)) {
        return false;
    }

    uint32_t ranges_len = 0;
    if (!extra.U32(ranges_len) || !extra.Skip(ranges_len)) {
        return false;
    }

    uint8_t name_len = 0;
    if (!extra.U8(name_len) || name_len > extra.Remaining()) {
        return false;
    }
    std::string pascal_bytes(name_len, '\0');
    if (name_len > 0 && !extra.Bytes(reinterpret_cast<uint8_t*>(pascal_bytes.data()), name_len)) {
        return false;
    }
    rec.name = Latin1ToUtf8(pascal_bytes);
    const size_t name_total = 1u + static_cast<size_t>(name_len);
    const size_t name_pad = (4u - (name_total % 4u)) % 4u;
    if (!extra.Skip(name_pad)) {
        return false;
    }

    ParseAdditionalLayerInfo(extra, rec, variant);
    return true;
}

Color32 PsdPixelFromChannels(uint16_t color_mode,
                             const std::vector<uint8_t>* ch0,
                             const std::vector<uint8_t>* ch1,
                             const std::vector<uint8_t>* ch2,
                             const std::vector<uint8_t>* ch3,
                             const std::vector<uint8_t>* alpha_ch,
                             const std::vector<uint8_t>& palette,
                             size_t idx) noexcept {
    const uint8_t a = alpha_ch ? (*alpha_ch)[idx] : kPsdMaxAlpha;
    if (a == 0) {
        return Color32(0, 0, 0, 0);
    }
    if (color_mode == kPsdModeRgb) {
        return Color32(ch0 ? (*ch0)[idx] : 0, ch1 ? (*ch1)[idx] : 0, ch2 ? (*ch2)[idx] : 0, a);
    }
    if (color_mode == kPsdModeGrayscale || color_mode == kPsdModeBitmap) {
        const uint8_t v = ch0 ? (*ch0)[idx] : 0;
        return Color32(v, v, v, a);
    }
    if (color_mode == kPsdModeIndexed && palette.size() >= kPsdIndexedPaletteBytes && ch0) {
        const uint8_t p = (*ch0)[idx];
        return Color32(palette[p], palette[kIndexedPaletteEntries + p],
                       palette[2u * kIndexedPaletteEntries + p], a);
    }
    if (color_mode == kPsdModeCmyk) {
        const uint32_t c = ch0 ? (*ch0)[idx] : kPsdMaxAlpha;
        const uint32_t m = ch1 ? (*ch1)[idx] : kPsdMaxAlpha;
        const uint32_t y = ch2 ? (*ch2)[idx] : kPsdMaxAlpha;
        const uint32_t k = ch3 ? (*ch3)[idx] : kPsdMaxAlpha;
        return Color32(static_cast<uint8_t>((c * k) / kPsdMaxAlpha),
                       static_cast<uint8_t>((m * k) / kPsdMaxAlpha),
                       static_cast<uint8_t>((y * k) / kPsdMaxAlpha),
                       a);
    }
    return Color32(0, 0, 0, 0);
}

int32_t PsdRectSide(int32_t low, int32_t high) noexcept {
    const int64_t side = int64_t{high} - low;
    return side > 0 && side <= std::numeric_limits<int32_t>::max() ? static_cast<int32_t>(side) : 0;
}

void WritePsdLayerPixels(Layer& layer,
                         const PsdLayerRecord& rec,
                         uint16_t color_mode,
                         const std::unordered_map<int16_t, std::vector<uint8_t>>& decoded,
                         const std::vector<uint8_t>& palette,
                         int32_t canvas_w,
                         int32_t canvas_h) {
    const int32_t w = PsdRectSide(rec.left, rec.right);
    const int32_t h = PsdRectSide(rec.top, rec.bottom);
    if (w <= 0 || h <= 0) {
        return;
    }
    auto find_ch = [&](int16_t id) -> const std::vector<uint8_t>* {
        auto it = decoded.find(id);
        return (it != decoded.end() && it->second.size() == static_cast<size_t>(w) * static_cast<size_t>(h))
            ? &it->second : nullptr;
    };
    const auto* ch0 = find_ch(0);
    const auto* ch1 = find_ch(1);
    const auto* ch2 = find_ch(2);
    const auto* ch3 = find_ch(3);
    const auto* alpha = find_ch(kPsdChannelAlpha);

    // A camada pode passar da borda (o Photoshop guarda o que ficou fora); o DRAW guarda só o canvas.
    const int32_t x0 = std::max(rec.left, 0);
    const int32_t x1 = std::min(rec.right, canvas_w);
    const int32_t y0 = std::max(rec.top, 0);
    const int32_t y1 = std::min(rec.bottom, canvas_h);
    for (int32_t y = y0; y < y1; ++y) {
        const size_t row = static_cast<size_t>(y - rec.top) * static_cast<size_t>(w);
        WriteGridRow(layer.Grid(), y, x0, x1, [&](int32_t x) {
            const size_t idx = row + static_cast<size_t>(x - rec.left);
            return PsdPixelFromChannels(color_mode, ch0, ch1, ch2, ch3, alpha, palette, idx);
        });
    }
    layer.Grid().PruneEmptyTiles();
}

void WritePsdLayerMask(Layer& layer,
                       const PsdLayerRecord& rec,
                       const std::vector<uint8_t>& mask_data,
                       int32_t canvas_w,
                       int32_t canvas_h) {
    const int32_t mw = PsdRectSide(rec.mask_left, rec.mask_right);
    const int32_t mh = PsdRectSide(rec.mask_top, rec.mask_bottom);
    layer.EnableMask(true);
    layer.SetMaskActive(!rec.mask_disabled);

    if (rec.mask_default_color == 0) {
        // Fora do retângulo da máscara, tudo escondido.
        FillSolidShared(layer.MaskGrid(), canvas_w, canvas_h, kPsdMaskHidden);
    }
    if (mw > 0 && mh > 0 && mask_data.size() == static_cast<size_t>(mw) * static_cast<size_t>(mh)) {
        const int32_t x0 = std::max(rec.mask_left, 0);
        const int32_t x1 = std::min(rec.mask_right, canvas_w);
        const int32_t y0 = std::max(rec.mask_top, 0);
        const int32_t y1 = std::min(rec.mask_bottom, canvas_h);
        for (int32_t y = y0; y < y1; ++y) {
            const size_t row = static_cast<size_t>(y - rec.mask_top) * static_cast<size_t>(mw);
            WriteGridRow(layer.MaskGrid(), y, x0, x1, [&](int32_t x) {
                const uint8_t shown = mask_data[row + static_cast<size_t>(x - rec.mask_left)];
                return Color32(0, 0, 0, static_cast<uint8_t>(kPsdMaxAlpha - shown));
            });
        }
    }
    layer.MaskGrid().PruneEmptyTiles();
}

void WritePsdMergedPixels(Layer& layer,
                          uint16_t color_mode,
                          const std::vector<std::vector<uint8_t>>& merged,
                          const std::vector<uint8_t>& palette,
                          int32_t width,
                          int32_t height) {
    const auto* ch0 = merged.size() > 0 ? &merged[0] : nullptr;
    const auto* ch1 = merged.size() > 1 ? &merged[1] : nullptr;
    const auto* ch2 = merged.size() > 2 ? &merged[2] : nullptr;
    const auto* ch3 = merged.size() > 3 ? &merged[3] : nullptr;
    const std::vector<uint8_t>* alpha = nullptr;
    if (color_mode == kPsdModeRgb && merged.size() >= 4) {
        alpha = &merged[3];
    } else if (color_mode == kPsdModeGrayscale && merged.size() >= 2) {
        alpha = &merged[1];
    }
    for (int32_t y = 0; y < height; ++y) {
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(width);
        WriteGridRow(layer.Grid(), y, 0, width, [&](int32_t x) {
            return PsdPixelFromChannels(color_mode, ch0, ch1, ch2, ch3, alpha, palette,
                                        row + static_cast<size_t>(x));
        });
    }
    layer.Grid().PruneEmptyTiles();
}

} // namespace Draw
