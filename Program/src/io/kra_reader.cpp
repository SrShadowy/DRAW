#include "kra_reader.hpp"
#include "kra_node_labels.hpp"
#include "kra_tile_decoder.hpp"
#include "zip_reader.hpp"
#include "../core/base/logger.hpp"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Draw {

namespace {

constexpr size_t kKraMaxFileBytes = 512u * 1024u * 1024u;
constexpr double kKraDefaultDpi = 300;
constexpr uint8_t kMaxAlpha = 255;

struct KraNode {
    std::string tag;
    std::unordered_map<std::string, std::string> attrs;
    std::vector<KraNode> children;
};

std::string UnescapeXml(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (size_t i = 0; i < sv.size(); ++i) {
        if (sv[i] != '&') {
            out.push_back(sv[i]);
            continue;
        }
        const size_t semi = sv.find(';', i + 1);
        if (semi == std::string_view::npos) {
            out.push_back('&');
            continue;
        }
        const std::string_view ent = sv.substr(i + 1, semi - i - 1);
        if (ent == "amp") out.push_back('&');
        else if (ent == "lt") out.push_back('<');
        else if (ent == "gt") out.push_back('>');
        else if (ent == "quot") out.push_back('"');
        else if (ent == "apos") out.push_back('\'');
        else out.append(sv.substr(i, semi - i + 1));
        i = semi;
    }
    return out;
}

void SkipXmlWs(std::string_view xml, size_t& pos) noexcept {
    while (pos < xml.size() && std::isspace(static_cast<unsigned char>(xml[pos]))) {
        ++pos;
    }
}

void ParseXmlAttributes(std::string_view body, std::unordered_map<std::string, std::string>& attrs) {
    size_t pos = 0;
    while (pos < body.size()) {
        SkipXmlWs(body, pos);
        if (pos >= body.size()) break;
        const size_t eq = body.find('=', pos);
        if (eq == std::string_view::npos) break;
        std::string key(body.substr(pos, eq - pos));
        while (!key.empty() && std::isspace(static_cast<unsigned char>(key.back()))) {
            key.pop_back();
        }
        pos = eq + 1;
        SkipXmlWs(body, pos);
        if (pos >= body.size() || (body[pos] != '"' && body[pos] != '\'')) break;
        const char quote = body[pos++];
        const size_t end_q = body.find(quote, pos);
        if (end_q == std::string_view::npos) break;
        attrs[std::move(key)] = UnescapeXml(body.substr(pos, end_q - pos));
        pos = end_q + 1;
    }
}

bool ParseXmlElement(std::string_view xml, size_t& pos, KraNode& out) {
    while (pos < xml.size()) {
        const size_t lt = xml.find('<', pos);
        if (lt == std::string_view::npos) return false;
        pos = lt + 1;
        if (pos >= xml.size()) return false;
        if (xml[pos] == '?' || xml[pos] == '!') {
            if (xml.compare(pos, 3, "!--") == 0) {
                const size_t end_c = xml.find("-->", pos + 3);
                if (end_c == std::string_view::npos) return false;
                pos = end_c + 3;
            } else {
                const size_t gt = xml.find('>', pos);
                if (gt == std::string_view::npos) return false;
                pos = gt + 1;
            }
            continue;
        }
        if (xml[pos] == '/') {
            return false;
        }
        break;
    }

    const size_t tag_start = pos;
    while (pos < xml.size() && !std::isspace(static_cast<unsigned char>(xml[pos]))
           && xml[pos] != '>' && xml[pos] != '/') {
        ++pos;
    }
    out.tag.assign(xml.substr(tag_start, pos - tag_start));

    const size_t gt = xml.find('>', pos);
    if (gt == std::string_view::npos) return false;
    const bool self_closing = (gt > pos && xml[gt - 1] == '/');
    const size_t attr_end = self_closing ? (gt - 1) : gt;
    ParseXmlAttributes(xml.substr(pos, attr_end - pos), out.attrs);
    pos = gt + 1;
    if (self_closing) {
        return true;
    }

    while (pos < xml.size()) {
        const size_t next_lt = xml.find('<', pos);
        if (next_lt == std::string_view::npos) break;
        if (next_lt + 1 < xml.size() && xml[next_lt + 1] == '/') {
            const size_t close_gt = xml.find('>', next_lt);
            pos = (close_gt == std::string_view::npos) ? xml.size() : (close_gt + 1);
            return true;
        }
        pos = next_lt;
        KraNode child;
        if (ParseXmlElement(xml, pos, child)) {
            out.children.push_back(std::move(child));
        } else {
            ++pos;
        }
    }
    return true;
}

const KraNode* FindChildByTag(const KraNode& node, std::string_view tag) noexcept {
    for (const KraNode& c : node.children) {
        if (c.tag == tag) return &c;
    }
    return nullptr;
}

std::string AttrStr(const KraNode& node, const char* key, const char* def = "") {
    auto it = node.attrs.find(key);
    return (it != node.attrs.end()) ? it->second : std::string(def);
}

int32_t AttrInt(const KraNode& node, const char* key, int32_t def = 0) noexcept {
    auto it = node.attrs.find(key);
    if (it == node.attrs.end() || it->second.empty()) return def;
    int32_t val = def;
    std::from_chars(it->second.data(), it->second.data() + it->second.size(), val);
    return val;
}

double AttrDouble(const KraNode& node, const char* key, double def) noexcept {
    auto it = node.attrs.find(key);
    if (it == node.attrs.end() || it->second.empty()) return def;
    char* end = nullptr;
    const double v = std::strtod(it->second.c_str(), &end);
    return (end != it->second.c_str() && v > 0) ? v : def;
}

BlendMode MapKraBlendMode(std::string_view op) noexcept {
    if (op == "multiply") return BlendMode::Multiply;
    if (op == "screen") return BlendMode::Screen;
    if (op == "overlay") return BlendMode::Overlay;
    if (op == "darken") return BlendMode::Darken;
    if (op == "lighten") return BlendMode::Lighten;
    if (op == "dodge") return BlendMode::ColorDodge;
    if (op == "burn") return BlendMode::ColorBurn;
    if (op == "hard_light") return BlendMode::HardLight;
    if (op == "soft_light" || op == "soft_light_svg") return BlendMode::SoftLight;
    if (op == "diff") return BlendMode::Difference;
    if (op == "color") return BlendMode::Color;
    if (op == "luminize" || op == "addition" || op == "add") return BlendMode::Luminosity;
    if (op == "linear_burn") return BlendMode::Shade;
    if (op == "linear light") return BlendMode::LinearLight;
    if (op == "hue") return BlendMode::Hue;
    return BlendMode::Normal;
}

const ZipEntry* FindKraLayerEntry(const ZipArchive& zip,
                                  const std::string& doc_name,
                                  const std::string& filename) {
    if (filename.empty()) return nullptr;
    if (!doc_name.empty()) {
        if (const ZipEntry* e = zip.Find(doc_name + "/layers/" + filename)) {
            return e;
        }
    }
    if (const ZipEntry* e = zip.Find("layers/" + filename)) {
        return e;
    }
    const std::string suffix = "/layers/" + filename;
    for (const ZipEntry& entry : zip.Entries()) {
        if (entry.name.size() >= suffix.size()
            && entry.name.compare(entry.name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return &entry;
        }
    }
    return nullptr;
}

void ApplyTransparencyMask(const KraNode& node,
                           const ZipArchive& zip,
                           const std::string& doc_name,
                           Layer& target_layer) {
    const std::string filename = AttrStr(node, "filename");
    const ZipEntry* entry = FindKraLayerEntry(zip, doc_name, filename);
    if (!entry) return;
    std::vector<uint8_t> raw;
    std::string err;
    if (!zip.Extract(*entry, raw, err)) return;
    if (DecodeKraLayerData(raw, AttrInt(node, "x", 0), AttrInt(node, "y", 0),
                           KraColorSpace::Alpha8, true, target_layer.MaskGrid())) {
        target_layer.EnableMask(true);
    } else {
        LOG_WARN("IO", "KRA: falha ao decodificar máscara '{}'", filename);
    }
}

void NoteUnsupported(const KraNode& node, const std::string& nodetype, std::vector<std::string>* unsupported) {
    if (unsupported != nullptr) {
        unsupported->push_back(AttrStr(node, "name", "sem nome") + " (" + KraNodeKindLabel(nodetype) + ")");
    }
}

// A primeira máscara de transparência vira a máscara da camada (F25); as outras ficam de fora.
void ImportKraMasks(const KraNode& masks, const ZipArchive& zip, const std::string& doc_name,
                    Layer& layer, std::vector<std::string>* unsupported) {
    bool has_mask = false;
    for (const KraNode& m : masks.children) {
        if (m.tag != "mask") continue;
        const std::string nodetype = AttrStr(m, "nodetype");
        if (nodetype == "transparencymask" && !has_mask) {
            ApplyTransparencyMask(m, zip, doc_name, layer);
            has_mask = true;
        } else {
            NoteUnsupported(m, nodetype, unsupported);
        }
    }
}

void ImportKraLayersBottomToTop(const KraNode& layers_node,
                                const ZipArchive& zip,
                                const std::string& doc_name,
                                KraColorSpace doc_cs,
                                int parent_folder_id,
                                Canvas& canvas,
                                std::vector<std::string>* unsupported) {
    for (auto it = layers_node.children.rbegin(); it != layers_node.children.rend(); ++it) {
        const KraNode& node = *it;
        if (node.tag != "layer") continue;
        const std::string nodetype = AttrStr(node, "nodetype", "paintlayer");

        if (nodetype == "grouplayer") {
            const int folder_id = canvas.NextLayerId();
            if (const KraNode* child_layers = FindChildByTag(node, "layers")) {
                ImportKraLayersBottomToTop(*child_layers, zip, doc_name, doc_cs, folder_id, canvas, unsupported);
            }
            auto folder = std::make_shared<Layer>(AttrStr(node, "name", "Pasta"), LayerType::Folder);
            folder->SetId(folder_id);
            folder->SetParentFolderId(parent_folder_id);
            folder->SetOpacity(static_cast<float>(AttrInt(node, "opacity", kMaxAlpha)) / static_cast<float>(kMaxAlpha));
            folder->SetVisible(AttrInt(node, "visible", 1) != 0);
            folder->SetLocked(AttrInt(node, "locked", 0) != 0);
            folder->SetCollapsed(AttrInt(node, "collapsed", 0) != 0);
            folder->SetBlendMode(MapKraBlendMode(AttrStr(node, "compositeop", "normal")));
            canvas.InsertLayer(canvas.LayerCount(), folder);
            continue;
        }

        if (nodetype != "paintlayer") {
            NoteUnsupported(node, nodetype, unsupported);
            continue;
        }

        LayerPtr layer = canvas.AddLayer(AttrStr(node, "name", "Camada"));
        layer->SetParentFolderId(parent_folder_id);
        layer->SetOpacity(static_cast<float>(AttrInt(node, "opacity", kMaxAlpha)) / static_cast<float>(kMaxAlpha));
        layer->SetVisible(AttrInt(node, "visible", 1) != 0);
        layer->SetLocked(AttrInt(node, "locked", 0) != 0);
        layer->SetLockTransparency(AttrInt(node, "alphalock", 0) != 0);
        layer->SetBlendMode(MapKraBlendMode(AttrStr(node, "compositeop", "normal")));

        const std::string cs_name = AttrStr(node, "colorspacename");
        const KraColorSpace layer_cs = cs_name.empty() ? doc_cs : ParseKraColorSpace(cs_name);
        if (const ZipEntry* entry = FindKraLayerEntry(zip, doc_name, AttrStr(node, "filename"))) {
            std::vector<uint8_t> raw;
            std::string err;
            if (zip.Extract(*entry, raw, err)) {
                if (!DecodeKraLayerData(raw, AttrInt(node, "x", 0), AttrInt(node, "y", 0),
                                        layer_cs, false, layer->Grid())) {
                    LOG_WARN("IO", "KRA: falha ao decodificar camada '{}'", layer->Name());
                }
            }
        }

        if (const KraNode* masks = FindChildByTag(node, "masks")) {
            ImportKraMasks(*masks, zip, doc_name, *layer, unsupported);
        }
    }
}

} // namespace

Status KraReader::LoadFromFile(const std::string& filepath, Canvas& out_canvas,
                               std::vector<std::string>* unsupported) {
    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return Status::IOError;
    }
    const std::streamsize file_size = file.tellg();
    if (file_size <= 0 || static_cast<size_t>(file_size) > kKraMaxFileBytes) {
        return Status::CorruptedData;
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(file_size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), file_size)) {
        return Status::IOError;
    }

    ZipArchive zip;
    std::string err;
    if (!zip.Load(std::move(bytes), err)) {
        return Status::CorruptedData;
    }

    const ZipEntry* maindoc_entry = zip.Find("maindoc.xml");
    if (!maindoc_entry) {
        return Status::UnsupportedVersion;
    }
    std::vector<uint8_t> xml_bytes;
    if (!zip.Extract(*maindoc_entry, xml_bytes, err)) {
        return Status::CorruptedData;
    }

    const std::string_view xml_sv(reinterpret_cast<const char*>(xml_bytes.data()), xml_bytes.size());
    size_t pos = 0;
    KraNode doc_node;
    if (!ParseXmlElement(xml_sv, pos, doc_node)) {
        return Status::CorruptedData;
    }

    const KraNode* image_node = (doc_node.tag == "IMAGE") ? &doc_node : FindChildByTag(doc_node, "IMAGE");
    if (!image_node) {
        return Status::CorruptedData;
    }

    const int32_t width = AttrInt(*image_node, "width", 0);
    const int32_t height = AttrInt(*image_node, "height", 0);
    if (width <= 0 || height <= 0 || width > kMaxCanvasDimensionPx || height > kMaxCanvasDimensionPx) {
        return Status::InvalidParam;
    }

    const double dpi = std::clamp(AttrDouble(*image_node, "x-res", kKraDefaultDpi),
                                  static_cast<double>(kMinCanvasDpi),
                                  static_cast<double>(kMaxCanvasDpi));
    const KraColorSpace doc_cs = ParseKraColorSpace(AttrStr(*image_node, "colorspacename", "RGBA"));
    const std::string doc_name = AttrStr(*image_node, "name");

    out_canvas = Canvas(width, height, dpi);
    out_canvas.ClearLayers();

    if (const KraNode* layers_node = FindChildByTag(*image_node, "layers")) {
        ImportKraLayersBottomToTop(*layers_node, zip, doc_name, doc_cs, 0, out_canvas, unsupported);
    }
    if (out_canvas.LayerCount() == 0) {
        out_canvas.AddLayer("Camada 1");
    }

    out_canvas.SetActiveLayerIndex(out_canvas.LayerCount() - 1);
    out_canvas.SetModified(false);
    LOG_INFO("IO", "KRA carregado: {}x{} px, {} camada(s)", width, height, out_canvas.LayerCount());
    return Status::Success;
}

} // namespace Draw
