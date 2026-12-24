#include "blend_notes.hpp"
#include "../core/canvas/canvas.hpp"
#include <algorithm>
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

void NoteFolderBlendMode(const std::string& folder_name, DrawLoadReport& report) {
    report.changed_items.push_back(folder_name + " (modo de mesclagem da pasta)");
}

void NoteIsolatedFolders(const Canvas& canvas, const std::vector<int>& isolated_folder_ids,
                         DrawLoadReport& report) {
    std::vector<int> noted;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer->Type() == LayerType::Folder || layer->Mode() == BlendMode::Normal || layer->IsClippingGroup()) {
            continue;   // recortada: mistura com a base dela, dentro ou fora de pasta
        }
        const Layer* folder = canvas.FindLayerById(layer->ParentFolderId());
        // O teto é só contra um ciclo de pastas vindo de arquivo malformado.
        for (size_t depth = 0; folder != nullptr && depth < canvas.LayerCount(); ++depth) {
            const int id = folder->Id();
            if (std::find(isolated_folder_ids.begin(), isolated_folder_ids.end(), id) != isolated_folder_ids.end()) {
                if (std::find(noted.begin(), noted.end(), id) == noted.end()) {
                    noted.push_back(id);
                    report.changed_items.push_back(
                        folder->Name() + " (pasta isolada: os modos de dentro agem também no que está embaixo)");
                }
                break;
            }
            folder = canvas.FindLayerById(folder->ParentFolderId());
        }
    }
}

} // namespace Draw
