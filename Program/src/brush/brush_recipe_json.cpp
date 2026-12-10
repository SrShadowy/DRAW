#include "brush_recipe_json.hpp"

#include <locale>
#include <sstream>

namespace Draw {

using namespace MiniJson;

// Editor, bloco 2: receita da textura.
std::string TextureRecipeJson(const TextureRecipe& r) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    std::string image_q;
    AppendEscapedJsonString(image_q, r.image_path);
    oss << "{\"source\": " << static_cast<int>(r.source) << ", \"image\": " << image_q
        << ", \"seed\": " << r.seed << ", \"size\": " << r.size << ", \"detail\": " << r.detail
        << ", \"scale\": " << r.scale << ", \"brightness\": " << r.brightness << ", \"contrast\": " << r.contrast
        << ", \"invert\": " << (r.invert ? "true" : "false") << ", \"cutoff_policy\": " << r.cutoff_policy
        << ", \"cutoff_left\": " << r.cutoff_left << ", \"cutoff_right\": " << r.cutoff_right << "}";
    return oss.str();
}

TextureRecipe ReadTextureRecipe(const JsonObject& obj) {
    TextureRecipe r;
    const auto it = obj.find("texture_recipe");
    const auto* rec = (it != obj.end()) ? std::get_if<JsonObject>(&it->second.data) : nullptr;
    if (!rec) {
        return r;
    }
    const int source = ReadInt(*rec, "source", 0);
    if (source < 0 || source > kMaxTextureSource) {
        return r;   // fonte desconhecida: fica só a máscara
    }
    r.source = static_cast<TextureSource>(source);
    r.image_path = ReadString(*rec, "image");
    r.seed = static_cast<uint32_t>(ReadDouble(*rec, "seed", r.seed));
    r.size = ReadInt(*rec, "size", r.size);
    r.detail = ReadInt(*rec, "detail", r.detail);
    r.scale = ReadDouble(*rec, "scale", r.scale);
    r.brightness = ReadDouble(*rec, "brightness", r.brightness);
    r.contrast = ReadDouble(*rec, "contrast", r.contrast);
    r.invert = ReadBool(*rec, "invert", r.invert);
    r.cutoff_policy = ReadInt(*rec, "cutoff_policy", r.cutoff_policy);
    r.cutoff_left = ReadInt(*rec, "cutoff_left", r.cutoff_left);
    r.cutoff_right = ReadInt(*rec, "cutoff_right", r.cutoff_right);
    return r;
}

// Editor, bloco 3: receita da ponta.
std::string TipRecipeJson(const TipRecipe& r) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << "{\"source\": " << static_cast<int>(r.source) << ", \"shape\": " << static_cast<int>(r.shape)
        << ", \"size\": " << r.size << ", \"ratio\": " << r.ratio << ", \"hardness_h\": " << r.hardness_h
        << ", \"hardness_v\": " << r.hardness_v << ", \"spikes\": " << r.spikes << ", \"randomness\": " << r.randomness
        << ", \"density\": " << r.density << ", \"seed\": " << r.seed << ", \"frames\": " << r.frames << "}";
    return oss.str();
}

TipRecipe ReadTipRecipe(const JsonObject& obj) {
    TipRecipe r;
    const auto it = obj.find("tip_recipe");
    const auto* rec = (it != obj.end()) ? std::get_if<JsonObject>(&it->second.data) : nullptr;
    if (!rec || ReadInt(*rec, "source", 0) != static_cast<int>(TipSource::Procedural)) {
        return r;
    }
    const int shape = ReadInt(*rec, "shape", 0);
    r.source = TipSource::Procedural;
    r.shape = (shape >= 0 && shape <= kMaxTipShape) ? static_cast<TipShape>(shape) : TipShape::Circle;
    r.size = ReadInt(*rec, "size", r.size);
    r.ratio = ReadDouble(*rec, "ratio", r.ratio);
    r.hardness_h = ReadDouble(*rec, "hardness_h", r.hardness_h);
    r.hardness_v = ReadDouble(*rec, "hardness_v", r.hardness_v);
    r.spikes = ReadInt(*rec, "spikes", r.spikes);
    r.randomness = ReadDouble(*rec, "randomness", r.randomness);
    r.density = ReadDouble(*rec, "density", r.density);
    r.seed = static_cast<uint32_t>(ReadDouble(*rec, "seed", r.seed));
    r.frames = ReadInt(*rec, "frames", r.frames);
    return r;
}

// Editor, bloco 5: sensores.
std::string SensorsJson(const std::vector<SensorLink>& links) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss.precision(17);
    oss << "[";
    for (size_t i = 0; i < links.size(); ++i) {
        const SensorLink& link = links[i];
        oss << (i ? ", " : "") << "{\"target\": " << static_cast<int>(link.target)
            << ", \"input\": " << static_cast<int>(link.input) << ", \"curve\": [";
        for (size_t k = 0; k < link.curve.size(); ++k) {
            oss << (k ? ", " : "") << "[" << link.curve[k].x << ", " << link.curve[k].y << "]";
        }
        oss << "]}";
    }
    oss << "]";
    return oss.str();
}

namespace {

bool ReadCurve(const JsonObject& rec, std::vector<CurvePoint>& curve) {
    const auto it = rec.find("curve");
    const auto* arr = (it != rec.end()) ? std::get_if<JsonArray>(&it->second.data) : nullptr;
    if (!arr || arr->size() > kMaxCurvePoints) {
        return false;
    }
    curve.clear();
    for (const JsonValue& point : *arr) {
        const auto* xy = std::get_if<JsonArray>(&point.data);
        const double* x = (xy && xy->size() == 2) ? std::get_if<double>(&(*xy)[0].data) : nullptr;
        const double* y = x ? std::get_if<double>(&(*xy)[1].data) : nullptr;
        if (!y) {
            return false;
        }
        curve.push_back({*x, *y});
    }
    return true;
}

} // namespace

std::vector<SensorLink> ReadSensors(const JsonObject& obj) {
    const auto it = obj.find("sensors");
    const auto* arr = (it != obj.end()) ? std::get_if<JsonArray>(&it->second.data) : nullptr;
    if (!arr || arr->size() > kMaxSensorLinks) {
        return {};
    }
    std::vector<SensorLink> links;
    for (const JsonValue& item : *arr) {
        const auto* rec = std::get_if<JsonObject>(&item.data);
        if (!rec) {
            return {};
        }
        const int target = ReadInt(*rec, "target", -1);
        const int input = ReadInt(*rec, "input", -1);
        if (target < 0 || target > kMaxSensorTarget || input < 0 || input > kMaxSensorInput) {
            return {};
        }
        SensorLink link;
        link.target = static_cast<SensorTarget>(target);
        link.input = static_cast<SensorInput>(input);
        if (!ReadCurve(*rec, link.curve)) {
            return {};
        }
        links.push_back(std::move(link));
    }
    return IsValidSensorList(links) ? links : std::vector<SensorLink>{};
}

} // namespace Draw
