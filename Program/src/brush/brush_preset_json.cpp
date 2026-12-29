#include "brush_preset_json.hpp"
#include "brush_param_catalog.hpp"
#include "brush_recipe_json.hpp"
#include "brush_tip.hpp"
#include "mini_json.hpp"

#include <algorithm>
#include <fstream>
#include <locale>
#include <sstream>

namespace Draw {

using namespace MiniJson;

namespace {

constexpr double kFallbackJsonBrushSize = 12.0;

std::string StringArrayJson(const std::vector<std::string>& values) {
    std::string out = "[";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        AppendEscapedJsonString(out, values[i]);
    }
    return out + "]";
}

// F40: tags do pincel, saneadas como na leitura (teto de quantidade e tamanho).
void ReadTags(const JsonObject& obj, BrushPreset& preset) {
    for (const std::string& tag : ReadStringArray(obj, "tags")) {
        if (preset.tags.size() >= kBrushPresetMaxTags) {
            break;
        }
        if (tag.empty() || tag.size() > kBrushTagMaxChars) {
            continue;
        }
        if (std::find(preset.tags.begin(), preset.tags.end(), tag) == preset.tags.end()) {
            preset.tags.push_back(tag);
        }
    }
}

// F21c: ids dos controles escondidos no painel da ferramenta (lista curta; vazia não é gravada).
std::string ToolPanelHiddenJson(const std::vector<BrushParamId>& ids) {
    std::string out = "[";
    bool first = true;
    for (BrushParamId pid : ids) {
        if (static_cast<std::size_t>(pid) >= kBrushParamCount) {
            continue;
        }
        if (!first) {
            out += ", ";
        }
        AppendEscapedJsonString(out, std::string(BrushParam(pid).id));
        first = false;
    }
    return out + "]";
}

void ReadToolPanelHidden(const JsonObject& obj, BrushPreset& preset) {
    for (const std::string& id : ReadStringArray(obj, "tool_panel_hidden")) {
        const BrushParamDesc* desc = FindBrushParam(id);
        if (!desc) {
            continue;
        }
        const bool already = std::find(preset.tool_panel_hidden.begin(), preset.tool_panel_hidden.end(),
                                       desc->pid) != preset.tool_panel_hidden.end();
        if (!already) {
            preset.tool_panel_hidden.push_back(desc->pid);
        }
    }
}

// F17: quadros da ponta animada; o 1º já é a custom_tip carregada de tip_path.
void LoadTipFrames(BrushPreset& p) {
    if (p.tip_frame_paths.size() < 2) return;
    for (const std::string& path : p.tip_frame_paths) {
        if (BrushTipPtr frame = BrushTip::FromFile(path)) {
            p.params.tip_frames.push_back(std::move(frame));
        }
    }
    if (!p.params.custom_tip && !p.params.tip_frames.empty()) {
        p.params.custom_tip = p.params.tip_frames.front();
    }
}

// Um valor do catálogo como o JSON sempre o gravou: inteiro, true/false ou o double do ostream.
void WriteParamValue(std::ostringstream& oss, const BrushParamDesc& desc, const BrushParams& params) {
    const double value = desc.get(params);
    switch (desc.kind) {
        case BrushParamKind::Real:
            oss << value;
            break;
        case BrushParamKind::Toggle:
            oss << (value != 0 ? "true" : "false");
            break;
        case BrushParamKind::Integer:
        case BrushParamKind::Choice:
            oss << static_cast<int>(value);
            break;
        case BrushParamKind::Color:
            oss << static_cast<uint32_t>(value);
            break;
    }
}

void WriteParams(std::ostringstream& oss, const BrushParams& params) {
    bool first = true;
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if ((desc.stores & kStorePresetJson) == 0) {
            continue;
        }
        oss << (first ? "" : ",\n") << "      \"" << desc.id << "\": ";
        WriteParamValue(oss, desc, params);
        first = false;
    }
    oss << "\n";
}

// Chave ausente ou de outro tipo = mantém o valor atual. Escolha (enum) fora da faixa também mantém.
void ReadParam(const JsonObject& pm, const BrushParamDesc& desc, BrushParams& params) {
    const std::string key(desc.id);
    const double current = desc.get(params);
    switch (desc.kind) {
        case BrushParamKind::Real:
            desc.set(params, ReadDouble(pm, key.c_str(), current));
            break;
        case BrushParamKind::Integer:
            desc.set(params, ReadInt(pm, key.c_str(), static_cast<int>(current)));
            break;
        case BrushParamKind::Toggle:
            desc.set(params, ReadBool(pm, key.c_str(), current != 0) ? 1 : 0);
            break;
        case BrushParamKind::Choice: {
            const int value = ReadInt(pm, key.c_str(), static_cast<int>(current));
            if (desc.InRange(value)) {
                desc.set(params, value);
            }
            break;
        }
        case BrushParamKind::Color:
            desc.set(params, ReadDouble(pm, key.c_str(), current));
            break;
    }
}

void ReadParams(const JsonObject& pm, BrushParams& params) {
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if ((desc.stores & kStorePresetJson) != 0) {
            ReadParam(pm, desc, params);
        }
    }
}

} // namespace

std::string BrushPresetsJson(const std::vector<BrushPreset>& presets) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << "[\n";
    bool first = true;
    for (const auto& p : presets) {
        if (p.is_builtin) {
            continue;
        }
        if (!first) {
            oss << ",\n";
        }
        first = false;

        std::string id_q, name_q, cat_q, topic_q, tip_q, icon_q;
        AppendEscapedJsonString(id_q, p.id);
        AppendEscapedJsonString(name_q, p.name);
        AppendEscapedJsonString(cat_q, p.category);
        AppendEscapedJsonString(topic_q, ToolCategoryStorageId(p.tool_category));
        AppendEscapedJsonString(tip_q, p.tip_image_path);
        AppendEscapedJsonString(icon_q, p.icon_key);
        std::string texture_q;
        AppendEscapedJsonString(texture_q, p.texture_path);
        std::string texture_library_q;
        AppendEscapedJsonString(texture_library_q, p.texture_library_id);

        oss << "  {\n"
            << "    \"id\": " << id_q << ",\n"
            << "    \"name\": " << name_q << ",\n"
            << "    \"category\": " << cat_q << ",\n";
        // Ausentes no arquivo antigo = Brush sem tags (o comportamento de hoje).
        if (p.tool_category != ToolCategory::Brush) {
            oss << "    \"tool_category\": " << topic_q << ",\n";
        }
        if (!p.tags.empty()) {
            oss << "    \"tags\": " << StringArrayJson(p.tags) << ",\n";
        }
        if (!p.icon_key.empty()) {
            oss << "    \"icon_key\": " << icon_q << ",\n";
        }
        if (!p.toolbar_shortcut.empty()) {
            std::string shortcut_q;
            AppendEscapedJsonString(shortcut_q, p.toolbar_shortcut);
            oss << "    \"toolbar_shortcut\": " << shortcut_q << ",\n";   // F34f
        }
        oss << "    \"tip_path\": " << tip_q << ",\n"
            << "    \"tip_frames\": " << StringArrayJson(p.tip_frame_paths) << ",\n"
            << "    \"texture_path\": " << texture_q << ",\n";
        if (!p.texture_library_id.empty()) {
            oss << "    \"texture_library_id\": " << texture_library_q << ",\n";
        }
        if (!p.tool_panel_hidden.empty()) {
            oss << "    \"tool_panel_hidden\": " << ToolPanelHiddenJson(p.tool_panel_hidden) << ",\n";
        }
        if (p.texture_recipe.source != TextureSource::Baked) {
            oss << "    \"texture_recipe\": " << TextureRecipeJson(p.texture_recipe) << ",\n";
        }
        if (p.tip_recipe.source != TipSource::Baked) {
            oss << "    \"tip_recipe\": " << TipRecipeJson(p.tip_recipe) << ",\n";
        }
        if (!p.params.sensors.empty()) {
            oss << "    \"sensors\": " << SensorsJson(p.params.sensors) << ",\n";
        }
        oss << "    \"params\": {\n";
        WriteParams(oss, p.params);
        oss << "    }\n"
            << "  }";
    }
    oss << "\n]\n";
    return oss.str();
}

bool ParseBrushPresetsJson(const std::string& content, std::vector<BrushPreset>& out_presets) {
    JsonValue root;
    if (!ParseJson(content, root)) {
        return false;
    }
    const auto* arr = std::get_if<JsonArray>(&root.data);
    if (!arr) {
        return false;
    }

    for (const auto& item : *arr) {
        const auto* obj = std::get_if<JsonObject>(&item.data);
        if (!obj) {
            continue;
        }

        BrushPreset p;
        p.id = ReadString(*obj, "id");
        p.name = ReadString(*obj, "name");
        p.category = ReadString(*obj, "category");
        p.tool_category = ParseToolCategoryStorageId(ReadString(*obj, "tool_category"));
        if (!IsPresetToolCategory(p.tool_category)) {
            p.tool_category = ToolCategory::Brush;   // valor estranho no arquivo = comportamento antigo
        }
        ReadTags(*obj, p);
        p.icon_key = ReadString(*obj, "icon_key");   // F34b: ausente = amostra do traço
        if (p.icon_key.size() > kBrushIconKeyMaxChars) {
            p.icon_key.clear();   // chave muito longa num arquivo não confiável
        }
        p.toolbar_shortcut = ReadString(*obj, "toolbar_shortcut");   // F34f: ausente = sem atalho
        if (p.toolbar_shortcut.size() > kBrushShortcutMaxChars) {
            p.toolbar_shortcut.clear();
        }
        p.tip_image_path = ReadString(*obj, "tip_path");
        p.tip_frame_paths = ReadStringArray(*obj, "tip_frames");
        p.texture_path = ReadString(*obj, "texture_path");
        p.texture_library_id = ReadString(*obj, "texture_library_id");
        if (p.texture_library_id.size() > kBrushTextureLibraryIdMaxChars) {
            p.texture_library_id.clear();
        }
        ReadToolPanelHidden(*obj, p);
        p.texture_recipe = ReadTextureRecipe(*obj);
        p.tip_recipe = ReadTipRecipe(*obj);
        if (!p.texture_path.empty()) {
            p.params.texture = BrushTip::FromFile(p.texture_path, kMaxTextureDimension);
        }
        p.is_builtin = false;
        p.params.size = kFallbackJsonBrushSize;

        if (!p.tip_image_path.empty()) {
            p.params.custom_tip = BrushTip::FromFile(p.tip_image_path);
        }
        LoadTipFrames(p);

        auto pm_it = obj->find("params");
        if (pm_it != obj->end()) {
            if (const auto* pm = std::get_if<JsonObject>(&pm_it->second.data)) {
                ReadParams(*pm, p.params);
            }
        }
        p.params.sensors = ReadSensors(*obj);

        out_presets.push_back(std::move(p));
    }

    return true;
}

bool SaveBrushPresetsJson(const std::string& file_path, const std::vector<BrushPreset>& presets) {
    std::ofstream out(file_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    const std::string payload = BrushPresetsJson(presets);
    out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    return out.good();
}

bool LoadBrushPresetsJson(const std::string& file_path, std::vector<BrushPreset>& out_presets) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return ParseBrushPresetsJson(content, out_presets);
}

} // namespace Draw
