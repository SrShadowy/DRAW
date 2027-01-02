#include "psd_layer_record_writer.hpp"
#include "psd_format.hpp"
#include "psd_layer_effects.hpp"
#include "psd_layer_parser.hpp"
#include "utf16_text.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace Draw {

namespace {

constexpr size_t kPsdPascalNameMax = 255;
constexpr size_t kPsdNameAlign = 4;
constexpr size_t kPsdBlockAlign = 4;
constexpr uint32_t kPsdMaskRecordBytes = 20;
constexpr size_t kPsdMaskRecordPadding = 2;
constexpr uint32_t kPsdFillOpacityBytes = 4;
constexpr size_t kPsdFillOpacityPadding = 3;
constexpr uint32_t kPsdLsctFolderBytes = 12;   // tipo + "8BIM" + chave do modo
constexpr uint32_t kPsdLsctDividerBytes = 4;   // só o tipo
constexpr size_t kUtf16UnitBytes = 2;
constexpr unsigned char kAsciiEnd = 0x80;
constexpr unsigned char kUtf8ContinuationMask = 0xC0;
constexpr unsigned char kUtf8ContinuationBits = 0x80;   // 10xxxxxx: byte do meio de um caractere
constexpr char kAsciiReplacement = '?';
constexpr int16_t kPsdChannelRed = 0;
constexpr int16_t kPsdChannelGreen = 1;
constexpr int16_t kPsdChannelBlue = 2;
constexpr const char* kPsdDividerName = "</Layer group>";
constexpr const char* kPsdPassThroughKey = "pass";
constexpr const char* kPsdNormalKey = "norm";

size_t RoundUp(size_t value, size_t align) {
    return (value + align - 1) / align * align;
}

uint8_t OpacityByte(float opacity) {
    const float clamped = std::clamp(opacity, 0.0f, 1.0f);
    return static_cast<uint8_t>(std::lround(clamped * static_cast<float>(kPsdMaxAlpha)));
}

void WriteBlockHeader(BigEndianWriter& out, const char* key, uint32_t length) {
    out.Tag("8BIM");
    out.Tag(key);
    out.U32(length);
}

// Nome antigo (Pascal): só ASCII, o resto vira '?'; o nome de verdade vai no "luni".
void WritePascalName(BigEndianWriter& out, const std::string& name) {
    std::string ascii;
    for (const char c : name) {
        if (ascii.size() == kPsdPascalNameMax) break;
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= kAsciiEnd) {
            // Só o byte inicial de cada caractere UTF-8 vira '?'; os de continuação somem.
            if ((byte & kUtf8ContinuationMask) != kUtf8ContinuationBits) ascii.push_back(kAsciiReplacement);
            continue;
        }
        ascii.push_back(c);
    }
    out.U8(static_cast<uint8_t>(ascii.size()));
    out.Bytes(reinterpret_cast<const uint8_t*>(ascii.data()), ascii.size());
    const size_t total = 1 + ascii.size();
    out.Zeros(RoundUp(total, kPsdNameAlign) - total);
}

void WriteUnicodeName(BigEndianWriter& out, const std::string& name) {
    const std::vector<uint16_t> units = Utf8ToUtf16(name);
    const size_t payload = sizeof(uint32_t) + units.size() * kUtf16UnitBytes;
    const size_t padded = RoundUp(payload, kPsdBlockAlign);
    WriteBlockHeader(out, "luni", static_cast<uint32_t>(padded));
    out.U32(static_cast<uint32_t>(units.size()));
    for (const uint16_t unit : units) {
        out.U16(unit);
    }
    out.Zeros(padded - payload);
}

void WriteMaskRecord(BigEndianWriter& out, const RectI& rect, bool active) {
    out.U32(kPsdMaskRecordBytes);
    out.I32(rect.y0);
    out.I32(rect.x0);
    out.I32(rect.y1);
    out.I32(rect.x1);
    out.U8(kPsdMaxAlpha);   // fora do retângulo: à mostra (sem ladrilho na máscara do DRAW)
    out.U8(active ? 0 : kPsdMaskFlagDisabled);   // posição relativa ao documento
    out.Zeros(kPsdMaskRecordPadding);
}

uint8_t RecordFlags(const PsdLayerEntry& entry) {
    uint8_t flags = kPsdFlagBit4Valid;
    if (entry.kind != PsdEntryKind::Pixels) {
        flags |= kPsdFlagPixelsIrrelevant;
    }
    if (entry.kind != PsdEntryKind::FolderEnd && !entry.layer->IsVisible()) {
        flags |= kPsdFlagHidden;
    }
    if (entry.kind == PsdEntryKind::Pixels && entry.layer->IsLockTransparency()) {
        flags |= kPsdFlagTransparencyProtected;
    }
    return flags;
}

} // namespace

const char* PsdBlendKey(BlendMode mode) noexcept {
    switch (mode) {
        case BlendMode::Multiply: return "mul ";
        case BlendMode::Screen: return "scrn";
        case BlendMode::Overlay: return "over";
        case BlendMode::Luminosity: return "lddg";
        case BlendMode::Shade: return "lbrn";
        case BlendMode::Color: return "colr";
        case BlendMode::Darken: return "dark";
        case BlendMode::Lighten: return "lite";
        case BlendMode::ColorDodge: return "div ";
        case BlendMode::ColorBurn: return "idiv";
        case BlendMode::HardLight: return "hLit";
        case BlendMode::SoftLight: return "sLit";
        case BlendMode::Difference: return "diff";
        case BlendMode::LinearLight: return "lLit";
        case BlendMode::Hue: return "hue ";
        case BlendMode::Saturation: return "sat ";
        case BlendMode::Luminance: return "lum ";
        case BlendMode::DarkerColor: return "dkCl";
        case BlendMode::LighterColor: return "lgCl";
        case BlendMode::Exclusion: return "smud";
        case BlendMode::VividLight: return "vLit";
        case BlendMode::PinLight: return "pLit";
        case BlendMode::HardMix: return "hMix";
        case BlendMode::Subtract: return "fsub";
        case BlendMode::Divide: return "fdiv";
        case BlendMode::Dissolve: return "diss";
        case BlendMode::Normal:
        case BlendMode::BinaryThreshold:
        default: return kPsdNormalKey;
    }
}

bool PsdUsesFillOpacity(BlendMode mode) noexcept {
    return mode == BlendMode::Luminosity || mode == BlendMode::Shade
        || mode == BlendMode::ColorDodge || mode == BlendMode::LinearLight;
}

// Pasta isolada leva o modo dela; a comum é "passar através": as camadas de dentro misturam com o que
// está embaixo.
static const char* PsdFolderKey(const Layer& folder) noexcept {
    return folder.IsolatesContent() ? PsdBlendKey(folder.Mode()) : kPsdPassThroughKey;
}

void WritePsdLength(BigEndianWriter& out, PsdVariant variant, uint64_t value) {
    if (variant == PsdVariant::Psb) {
        out.U64(value);
    } else {
        out.U32(static_cast<uint32_t>(value));
    }
}

bool PatchPsdLength(BigEndianWriter& out, PsdVariant variant, std::streamoff at, uint64_t value) {
    if (variant == PsdVariant::Psb) {
        out.PatchU64(at, value);
        return true;
    }
    if (value > std::numeric_limits<uint32_t>::max()) {
        return false;
    }
    out.PatchU32(at, static_cast<uint32_t>(value));
    return true;
}

void WritePsdLayerRecord(BigEndianWriter& out, PsdLayerEntry& entry, PsdVariant variant) {
    const Layer& layer = *entry.layer;
    const bool pixels = entry.kind == PsdEntryKind::Pixels;
    out.I32(entry.rect.y0);
    out.I32(entry.rect.x0);
    out.I32(entry.rect.y1);
    out.I32(entry.rect.x1);

    std::vector<int16_t> channel_ids = {kPsdChannelAlpha, kPsdChannelRed, kPsdChannelGreen, kPsdChannelBlue};
    if (entry.HasMask()) {
        channel_ids.push_back(kPsdChannelMask);
    }
    out.U16(static_cast<uint16_t>(channel_ids.size()));
    for (const int16_t id : channel_ids) {
        out.I16(id);
        entry.length_at.push_back(out.Tell());
        WritePsdLength(out, variant, 0);
    }

    const bool fill_mode = pixels && PsdUsesFillOpacity(layer.Mode());
    const uint8_t layer_opacity = OpacityByte(layer.Opacity());
    out.Tag("8BIM");
    if (entry.kind == PsdEntryKind::Folder) {
        out.Tag(PsdFolderKey(layer));
    } else if (entry.kind == PsdEntryKind::FolderEnd) {
        out.Tag(kPsdNormalKey);
    } else {
        out.Tag(PsdBlendKey(layer.Mode()));
    }
    const bool full_record_opacity = entry.kind == PsdEntryKind::FolderEnd || fill_mode;
    out.U8(full_record_opacity ? kPsdMaxAlpha : layer_opacity);
    out.U8((pixels && layer.IsClippingGroup()) ? 1 : 0);
    out.U8(RecordFlags(entry));
    out.U8(0);   // filler

    const std::streamoff extra_at = out.Tell();
    out.U32(0);
    if (entry.HasMask()) {
        WriteMaskRecord(out, entry.mask_rect, layer.IsMaskActive());
    } else {
        out.U32(0);
    }
    out.U32(0);   // faixas de mesclagem: nenhuma
    const std::string name = (entry.kind == PsdEntryKind::FolderEnd) ? kPsdDividerName : layer.Name();
    WritePascalName(out, name);
    WriteUnicodeName(out, name);
    if (fill_mode) {
        WriteBlockHeader(out, "iOpa", kPsdFillOpacityBytes);
        out.U8(layer_opacity);
        out.Zeros(kPsdFillOpacityPadding);
    }
    if (entry.kind != PsdEntryKind::FolderEnd && layer.HasBorder()) {
        WritePsdBorderEffect(out, layer.Border());
    }
    if (entry.kind == PsdEntryKind::Folder) {
        WriteBlockHeader(out, "lsct", kPsdLsctFolderBytes);
        out.U32(layer.IsCollapsed() ? kLsctClosedFolder : kLsctOpenFolder);
        out.Tag("8BIM");
        out.Tag(PsdFolderKey(layer));
    } else if (entry.kind == PsdEntryKind::FolderEnd) {
        WriteBlockHeader(out, "lsct", kPsdLsctDividerBytes);
        out.U32(kLsctBoundingDivider);
    }
    out.PatchU32(extra_at, static_cast<uint32_t>(out.Tell() - extra_at - kPsdLengthFieldBytes));
}

} // namespace Draw
