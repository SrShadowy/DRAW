#include "blend_notes.hpp"
#include <utility>

namespace Draw {

namespace {

// Chaves do Krita e do Photoshop com o nome que os programas mostram em português.
constexpr std::pair<std::string_view, std::string_view> kMissingModes[] = {
    {"diss", "Dissolver"},          {"dissolve", "Dissolver"},
    {"smud", "Exclusão"},           {"exclusion", "Exclusão"},
    {"vLit", "Luz brilhante"},      {"vivid_light", "Luz brilhante"},
    {"pLit", "Luz do pino"},        {"pin_light", "Luz do pino"},
    {"hMix", "Mistura sólida"},     {"hard_mix_photoshop", "Mistura sólida"},
    {"sat ", "Saturação"},          {"saturation", "Saturação"},
    {"lum ", "Luminosidade"},       {"luminize", "Luminosidade"},
    {"dkCl", "Cor mais escura"},    {"darker color", "Cor mais escura"},
    {"lgCl", "Cor mais clara"},     {"lighter color", "Cor mais clara"},
    {"fsub", "Subtrair"},           {"subtract", "Subtrair"},
    {"fdiv", "Dividir"},            {"divide", "Dividir"},
    {"erase", "Apagar"},            {"behind", "Atrás"},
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
