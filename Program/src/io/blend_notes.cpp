#include "blend_notes.hpp"
#include <utility>

namespace Draw {

namespace {

// Chaves do Krita que não têm par aqui, com o nome que ele mostra em português.
constexpr std::pair<std::string_view, std::string_view> kMissingModes[] = {
    {"erase", "Apagar"},            {"behind", "Atrás"},
    {"hard mix", "Mistura sólida do Krita"},
    {"inverse_subtract", "Subtração inversa"},
};

} // namespace

std::string MissingBlendModeLabel(std::string_view key) {
    for (const auto& [known, label] : kMissingModes) {
        if (known == key) {
            return std::string(label);
        }
    }
    return std::string(key);
}

void NoteMissingBlendMode(const std::string& layer_name, std::string_view key, DrawLoadReport& report) {
    report.changed_items.push_back(layer_name + " (modo " + MissingBlendModeLabel(key) + ", abriu como Normal)");
}

} // namespace Draw
