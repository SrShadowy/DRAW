#include "psd_layer_effects.hpp"
#include "psd_descriptor.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr uint32_t kEffectsVersion = 0;
constexpr uint32_t kDescriptorVersion = 16;
constexpr double kPercent = 100;
constexpr double kMaxChannel = 255;
constexpr std::streamoff kLengthBytes = 4;
constexpr std::streamoff kBlockAlign = 4;
constexpr uint32_t kEffectsFields = 3;
constexpr uint32_t kStrokeFields = 7;
constexpr uint32_t kColorFields = 3;

uint8_t ChannelOf(const PsdDescriptorValue& color, const char* key) noexcept {
    const double value = color.NumberOf(key, 0);
    return std::isfinite(value) ? static_cast<uint8_t>(std::lround(std::clamp<double>(value, 0, kMaxChannel))) : 0;
}

double WholeWidth(const BorderEffect& border) noexcept {
    return std::max<double>(1, std::round(border.WidthPx()));
}

// O traçado externo, de cor lisa e modo Normal. Dentro, no centro, degradê ou outro modo não têm par aqui.
bool ToBorder(const PsdDescriptorValue& stroke, BorderEffect& border) {
    const PsdDescriptorValue* color = stroke.Find("Clr ");
    if (stroke.TokenOf("Styl") != "OutF" || stroke.TokenOf("PntT") != "SClr" || stroke.TokenOf("Md  ") != "Nrml" ||
        color == nullptr || color->Find("Rd  ") == nullptr) {
        return false;
    }
    const double width = stroke.NumberOf("Sz  ", 0);
    if (!(width >= kMinBorderWidthPx && width <= kMaxBorderWidthPx)) {
        return false;
    }
    border.SetEnabled(true);
    border.SetWidthPx(width);
    border.SetHardness(1);
    border.SetOpacity(stroke.NumberOf("Opct", kPercent) / kPercent);
    border.SetColor(Color32(ChannelOf(*color, "Rd  "), ChannelOf(*color, "Grn "), ChannelOf(*color, "Bl  "),
                            static_cast<uint8_t>(kMaxChannel)));
    return true;
}

void ReadEffect(const PsdDescriptorValue& effect, bool stroke, PsdLayerEffects& out) {
    if (effect.type != "Objc" || effect.NumberOf("enab", 0) == 0) {
        return;
    }
    if (!stroke || out.border.Enabled() || !ToBorder(effect, out.border)) {
        out.has_others = true;
    }
}

} // namespace

bool ReadPsdLayerEffects(BigEndianCursor block, PsdLayerEffects& out) {
    uint32_t effects_version = 0;
    uint32_t descriptor_version = 0;
    PsdDescriptorValue root;
    if (!block.U32(effects_version) || !block.U32(descriptor_version) || descriptor_version != kDescriptorVersion ||
        !ReadPsdDescriptor(block, root)) {
        return false;
    }
    out = {};
    if (root.NumberOf("masterFXSwitch", 1) == 0) {
        return true;   // o olho dos efeitos está fechado: nada aparece
    }
    for (const PsdDescriptorValue& item : root.items) {
        if (item.type == "VlLs") {   // "lmfx": vários efeitos do mesmo tipo
            for (const PsdDescriptorValue& effect : item.items) {
                ReadEffect(effect, item.key == "frameFXMulti", out);
            }
            continue;
        }
        ReadEffect(item, item.key == "FrFX", out);
    }
    return true;
}

bool PsdKeepsBorderExactly(const BorderEffect& border) noexcept {
    return border.Hardness() >= 1 && border.WidthPx() == WholeWidth(border);
}

void WritePsdBorderEffect(BigEndianWriter& out, const BorderEffect& border) {
    out.Tag("8BIM");
    out.Tag("lfx2");
    const std::streamoff length_at = out.Tell();
    out.U32(0);
    out.U32(kEffectsVersion);
    out.U32(kDescriptorVersion);
    PsdWriteObjectHead(out, "null", kEffectsFields);
    PsdWriteUnit(out, "Scl ", "#Prc", kPercent);
    PsdWriteBool(out, "masterFXSwitch", true);
    PsdWriteKey(out, "FrFX");
    out.Tag("Objc");
    PsdWriteObjectHead(out, "FrFX", kStrokeFields);
    PsdWriteBool(out, "enab", true);
    PsdWriteEnum(out, "Styl", "FStl", "OutF");
    PsdWriteEnum(out, "PntT", "FrFl", "SClr");
    PsdWriteEnum(out, "Md  ", "BlnM", "Nrml");
    // A cor do DRAW tem alfa próprio: no Photoshop ele entra na opacidade do traçado.
    PsdWriteUnit(out, "Opct", "#Prc", border.Opacity() * border.Color().a / kMaxChannel * kPercent);
    PsdWriteUnit(out, "Sz  ", "#Pxl", WholeWidth(border));
    PsdWriteKey(out, "Clr ");
    out.Tag("Objc");
    PsdWriteObjectHead(out, "RGBC", kColorFields);
    PsdWriteDouble(out, "Rd  ", border.Color().r);
    PsdWriteDouble(out, "Grn ", border.Color().g);
    PsdWriteDouble(out, "Bl  ", border.Color().b);
    while ((out.Tell() - length_at - kLengthBytes) % kBlockAlign != 0) {
        out.U8(0);
    }
    out.PatchU32(length_at, static_cast<uint32_t>(out.Tell() - length_at - kLengthBytes));
}

} // namespace Draw
