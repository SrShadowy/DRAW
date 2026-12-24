#include "gradient_ramp.hpp"
#include "../base/ui_text_mark.hpp"

#include <algorithm>

namespace Draw {

namespace {

constexpr auto kPrimary = GradientColorSource::Primary;
constexpr auto kSecondary = GradientColorSource::Secondary;

GradientStop FromPalette(int position, GradientColorSource source, uint8_t opacity = kGradientOpaque) {
    return {static_cast<uint16_t>(position), source, Color32::Black(), opacity};
}

GradientStop Ink(int position, uint8_t r, uint8_t g, uint8_t b) {
    return {static_cast<uint16_t>(position), GradientColorSource::Fixed, Color32(r, g, b), kGradientOpaque};
}

template <typename Presets>
bool HasStops(const Presets& presets, const std::vector<GradientStop>& stops) {
    return std::any_of(presets.begin(), presets.end(),
                       [&](const GradientPreset& preset) { return preset.stops == stops; });
}

template <typename Presets>
bool HasName(const Presets& presets, const std::string& name) {
    return std::any_of(presets.begin(), presets.end(),
                       [&](const GradientPreset& preset) { return preset.name == name; });
}

} // namespace

const std::vector<GradientPreset>& FactoryGradients() {
    static const std::vector<GradientPreset> kFactory{
        {DRAW_UI_TEXT("Draw::UiText", "Principal → secundária"), {FromPalette(0, kPrimary), FromPalette(1000, kSecondary)}},
        {DRAW_UI_TEXT("Draw::UiText", "Principal → transparente"), {FromPalette(0, kPrimary), FromPalette(1000, kPrimary, 0)}},
        {DRAW_UI_TEXT("Draw::UiText", "Preto → branco"), {Ink(0, 0, 0, 0), Ink(1000, 255, 255, 255)}},
        {DRAW_UI_TEXT("Draw::UiText", "Pôr do sol"), {Ink(0, 43, 27, 84), Ink(350, 170, 48, 110), Ink(650, 242, 112, 74), Ink(1000, 255, 214, 120)}},
        {DRAW_UI_TEXT("Draw::UiText", "Céu"), {Ink(0, 28, 84, 168), Ink(600, 112, 176, 232), Ink(1000, 226, 242, 252)}},
        {DRAW_UI_TEXT("Draw::UiText", "Arco-íris"), {Ink(0, 255, 0, 0), Ink(167, 255, 255, 0), Ink(333, 0, 255, 0), Ink(500, 0, 255, 255),
                       Ink(667, 0, 0, 255), Ink(833, 255, 0, 255), Ink(1000, 255, 0, 0)}},
        {DRAW_UI_TEXT("Draw::UiText", "Metal"), {Ink(0, 92, 98, 108), Ink(300, 226, 231, 237), Ink(500, 134, 142, 153), Ink(700, 242, 245, 248),
                   Ink(1000, 104, 111, 122)}},
    };
    return kFactory;
}

GradientLibrary::GradientLibrary() : active(FactoryGradients().front()) {}

bool SanitizeGradient(GradientPreset& preset) {
    if (preset.stops.size() < kMinGradientStops || preset.stops.size() > kMaxGradientStops ||
        preset.name.size() > kMaxGradientNameBytes) {
        return false;
    }
    for (GradientStop& stop : preset.stops) {
        if (stop.position > kGradientPositionMax || stop.source > kMaxGradientColorSource) {
            return false;
        }
        stop.color.a = kGradientOpaque;
    }
    std::stable_sort(preset.stops.begin(), preset.stops.end(),
                     [](const GradientStop& a, const GradientStop& b) { return a.position < b.position; });
    return true;
}

void SanitizeGradients(GradientLibrary& library) {
    if (!SanitizeGradient(library.active)) {
        library.active = FactoryGradients().front();
    }
    std::erase_if(library.presets,
                  [](GradientPreset& preset) { return preset.name.empty() || !SanitizeGradient(preset); });
    if (library.presets.size() > kMaxGradientPresets) {
        library.presets.resize(kMaxGradientPresets);
    }
}

int AddGradientPresets(GradientLibrary& library, const std::vector<GradientPreset>& incoming) {
    int added = 0;
    for (GradientPreset preset : incoming) {
        if (library.presets.size() >= kMaxGradientPresets) {
            break;
        }
        if (preset.name.empty() || !SanitizeGradient(preset) || HasStops(library.presets, preset.stops) ||
            HasStops(FactoryGradients(), preset.stops)) {
            continue;
        }
        const std::string base = preset.name;
        for (int number = 2; HasName(library.presets, preset.name) || HasName(FactoryGradients(), preset.name);
             ++number) {
            const std::string suffix = " (" + std::to_string(number) + ")";
            size_t keep = std::min(base.size(), kMaxGradientNameBytes - suffix.size());
            while (keep > 0 && keep < base.size() && (static_cast<uint8_t>(base[keep]) & 0xC0) == 0x80) {
                --keep;   // não corta uma letra acentuada (UTF-8) ao meio
            }
            preset.name = base.substr(0, keep) + suffix;
        }
        library.presets.push_back(std::move(preset));
        ++added;
    }
    return added;
}

GradientRamp ResolveGradient(const GradientPreset& preset, Color32 primary, Color32 secondary) {
    GradientRamp ramp;
    ramp.reserve(preset.stops.size());
    for (const GradientStop& stop : preset.stops) {
        const Color32 color = stop.source == kPrimary     ? primary
                              : stop.source == kSecondary ? secondary
                                                          : stop.color;
        ramp.push_back({static_cast<double>(stop.position) / kGradientPositionMax, color,
                        static_cast<double>(stop.opacity) / kGradientOpaque});
    }
    return ramp;
}

GradientSample SampleGradient(const GradientRamp& ramp, double t) noexcept {
    size_t next = 1;
    while (next + 1 < ramp.size() && t > ramp[next].position) {
        ++next;
    }
    const ResolvedGradientStop& a = ramp[next - 1];
    const ResolvedGradientStop& b = ramp[next];
    const double span = b.position - a.position;
    // Duas paradas no mesmo lugar: troca seca de cor.
    const double local = span > 0 ? std::clamp((t - a.position) / span, 0.0, 1.0) : (t > a.position ? 1.0 : 0.0);
    const double rest = 1.0 - local;
    // Trunca, como o degradê de duas cores sempre fez: os pixels dele não mudam.
    const auto mix = [&](uint8_t from, uint8_t to) { return static_cast<uint8_t>(from * rest + to * local); };
    return {Color32(mix(a.color.r, b.color.r), mix(a.color.g, b.color.g), mix(a.color.b, b.color.b),
                    mix(a.color.a, b.color.a)),
            a.opacity * rest + b.opacity * local};
}

} // namespace Draw
