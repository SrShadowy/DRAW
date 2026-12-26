#include "brush_palette_layout.hpp"
#include "atomic_file.hpp"
#include "../brush/mini_json.hpp"
#include "../core/base/logger.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <utility>

namespace Draw {

namespace fs = std::filesystem;

namespace {

constexpr char kOrderKey[] = "order";
constexpr char kRemovedKey[] = "removed_builtins";
constexpr std::uintmax_t kMaxLayoutBytes = 4u << 20;   // entrada não confiável

const std::string& LayoutKey(const BrushPreset& preset) {
    return preset.id.empty() ? preset.name : preset.id;
}

void AppendStringArray(std::string& json, const char* key, const std::vector<std::string>& values) {
    json += "  \"";
    json += key;
    json += "\": [";
    for (std::size_t i = 0; i < values.size(); ++i) {
        json += i == 0 ? "\n    " : ",\n    ";
        MiniJson::AppendEscapedJsonString(json, values[i]);
    }
    json += "\n  ]";
}

bool ReadLayoutFile(const fs::path& path, std::string& out) {
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec || size > kMaxLayoutBytes) {
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

} // namespace

bool SavePaletteLayout(const std::string& config_dir, const std::vector<BrushPreset>& presets,
                       const std::vector<std::string>& removed_builtins) {
    std::vector<std::string> order;
    order.reserve(presets.size());
    for (const BrushPreset& preset : presets) {
        order.push_back(LayoutKey(preset));
    }
    std::string json = "{\n";
    AppendStringArray(json, kOrderKey, order);
    json += ",\n";
    AppendStringArray(json, kRemovedKey, removed_builtins);
    json += "\n}\n";

    const fs::path path = fs::path(config_dir) / kPaletteLayoutFile;
    std::string current;
    if (ReadLayoutFile(path, current) && current == json) {
        return true;
    }
    AtomicFileWriter writer(path.string());
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(json.data(), static_cast<std::streamsize>(json.size()));
    if (!writer.Stream().good()) {
        writer.Abort();
        return false;
    }
    return IsOk(writer.Commit());
}

void ApplyPaletteLayout(const std::string& config_dir, std::vector<BrushPreset>& presets) {
    std::string content;
    if (!ReadLayoutFile(fs::path(config_dir) / kPaletteLayoutFile, content)) {
        return;
    }
    MiniJson::JsonValue root;
    const auto* layout = MiniJson::ParseJson(content, root) ? std::get_if<MiniJson::JsonObject>(&root.data) : nullptr;
    if (!layout) {
        LOG_WARN("BrushStore", "Arrumação da paleta ilegível; vale a ordem de fábrica");
        return;
    }
    const std::vector<std::string> removed = MiniJson::ReadStringArray(*layout, kRemovedKey);
    std::erase_if(presets, [&removed](const BrushPreset& preset) {
        return preset.is_builtin && std::find(removed.begin(), removed.end(), preset.id) != removed.end();
    });

    // Id repetido é possível: cada posição gravada serve a um pincel, na ordem em que aparecem.
    std::unordered_map<std::string, std::vector<std::size_t>> places;
    const std::vector<std::string> order = MiniJson::ReadStringArray(*layout, kOrderKey);
    for (std::size_t i = order.size(); i-- > 0;) {
        places[order[i]].push_back(i);   // de trás para a frente: o último da lista é o primeiro lugar
    }
    std::vector<std::pair<std::size_t, BrushPreset>> placed;
    placed.reserve(presets.size());
    std::size_t place = 0;
    for (BrushPreset& preset : presets) {
        const auto it = places.find(LayoutKey(preset));
        if (it != places.end() && !it->second.empty()) {
            place = it->second.back();
            it->second.pop_back();
        }
        placed.emplace_back(place, std::move(preset));   // desconhecido: o lugar do anterior
    }
    std::stable_sort(placed.begin(), placed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t i = 0; i < placed.size(); ++i) {
        presets[i] = std::move(placed[i].second);
    }
}

} // namespace Draw
