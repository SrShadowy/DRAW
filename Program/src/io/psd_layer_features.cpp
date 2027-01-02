#include "psd_layer_features.hpp"
#include "psd_layer_effects.hpp"
#include "psd_layer_parser.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <string_view>

namespace Draw {

namespace {

constexpr const char* kAdjustmentKeys[] = {
    "brit", "levl", "curv", "expA", "vibA", "hue ", "hue2", "blnc", "blwh", "phfl",
    "mixr", "clrL", "nvrt", "post", "thrs", "grdm", "selc",
};
constexpr const char* kFillKeys[] = {"SoCo", "GdFl", "PtFl"};

template <size_t N>
bool IsOneOf(const uint8_t key[4], const char* const (&keys)[N]) noexcept {
    return std::any_of(std::begin(keys), std::end(keys), [key](const char* k) { return PsdTagEquals(key, k); });
}

bool Contains(BigEndianCursor block, std::string_view needle) noexcept {
    const std::string_view bytes(reinterpret_cast<const char*>(block.Position()), block.Remaining());
    return bytes.find(needle) != std::string_view::npos;
}

// O Photoshop mantém o bloco de efeitos mesmo com o olho deles fechado.
bool HasActiveEffects(BigEndianCursor block) noexcept {
    using namespace std::string_view_literals;
    return !Contains(block, "masterFXSwitchbool\0"sv) && HasEnabledEffect(block);
}

} // namespace

// No descritor, um campo sim/não é o nome, o tipo "bool" e um byte: basta procurar por ele, sem
// interpretar o descritor inteiro.
bool HasEnabledEffect(BigEndianCursor block) noexcept {
    using namespace std::string_view_literals;
    return Contains(block, "enabbool\1"sv);
}

const char* PsdUnsupportedFeature(const uint8_t key[4], BigEndianCursor block, BorderEffect& border) {
    if (IsOneOf(key, kAdjustmentKeys)) {
        return DRAW_UI_TEXT("Draw::UiText", "camada de ajuste");
    }
    if (IsOneOf(key, kFillKeys)) {
        return DRAW_UI_TEXT("Draw::UiText", "camada de preenchimento");
    }
    if (!PsdTagEquals(key, "lfx2") && !PsdTagEquals(key, "lmfx")) {
        return nullptr;
    }
    PsdLayerEffects effects;
    const bool understood = ReadPsdLayerEffects(block, effects);
    if (understood && effects.border.Enabled()) {
        border = effects.border;
    }
    if (understood ? effects.has_others : HasActiveEffects(block)) {
        return DRAW_UI_TEXT("Draw::UiText", "efeitos de camada");
    }
    return nullptr;
}

} // namespace Draw
