#include "blend_notes.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <utility>

namespace Draw {

namespace {

// Chaves do Krita que não têm par aqui, com o nome que ele mostra em português.
constexpr std::pair<std::string_view, std::string_view> kMissingModes[] = {
    {"erase", DRAW_UI_TEXT("Draw::UiText", "Apagar tinta")},            {"behind", DRAW_UI_TEXT("Draw::UiText", "Atrás")},
    {"hard mix", DRAW_UI_TEXT("Draw::UiText", "Mistura sólida do Krita")},
    {"inverse_subtract", DRAW_UI_TEXT("Draw::UiText", "Subtração inversa")},
};

} // namespace

std::string MissingBlendModeLabel(std::string_view key) {
    for (const auto& [known, label] : kMissingModes) {
        if (known == key) {
            return TranslateUiText("Draw::UiText", label.data());
        }
    }
    return std::string(key);
}

void NoteMissingBlendMode(const std::string& layer_name, std::string_view key, DrawLoadReport& report) {
    report.changed_items.push_back(layer_name + TranslateUiText("Draw::UiText", " (modo ") + MissingBlendModeLabel(key) + TranslateUiText("Draw::UiText", ", abriu como Normal)"));
}

} // namespace Draw
