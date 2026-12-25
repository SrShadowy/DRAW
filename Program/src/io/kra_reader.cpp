#include "kra_reader.hpp"
#include "blend_notes.hpp"
#include "icc_linear.hpp"
#include "kra_node_labels.hpp"
#include "kra_tile_decoder.hpp"
#include "kra_xml.hpp"
#include "psd_layer_features.hpp"
#include "solid_fill.hpp"
#include "zip_reader.hpp"
#include "../core/base/logger.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <algorithm>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

namespace Draw {

namespace {

constexpr size_t kKraMaxFileBytes = 512u * 1024u * 1024u;
constexpr double kKraDefaultDpi = 300;
constexpr uint8_t kMaxAlpha = 255;

// "Herdar alfa": o Krita desliga o último canal (o alfa) da camada. É a camada de recorte daqui.
bool InheritsAlpha(const KraNode& node) {
    const std::string flags = AttrStr(node, "channelflags");
    return !flags.empty() && flags.back() == '0';
}

// nullopt = o DRAW não tem o modo. Os pares foram conferidos contra a imagem que o Krita 6 compõe
// (2026-12-24): "luminize" troca só o brilho, não é a Adição daqui (`Luminosity`).
std::optional<BlendMode> MapKraBlendMode(std::string_view op) noexcept {
    if (op == "normal") return BlendMode::Normal;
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
    if (op == "add" || op == "linear_dodge") return BlendMode::Luminosity;
    if (op == "linear_burn") return BlendMode::Shade;
    if (op == "linear light") return BlendMode::LinearLight;
    if (op == "hue") return BlendMode::Hue;
    if (op == "saturation") return BlendMode::Saturation;
    if (op == "luminize") return BlendMode::Luminance;
    if (op == "darker color") return BlendMode::DarkerColor;
    if (op == "lighter color") return BlendMode::LighterColor;
    if (op == "exclusion") return BlendMode::Exclusion;
    if (op == "vivid_light") return BlendMode::VividLight;
    if (op == "pin_light") return BlendMode::PinLight;
    if (op == "hard_mix_photoshop") return BlendMode::HardMix;
    if (op == "subtract") return BlendMode::Subtract;
    if (op == "divide") return BlendMode::Divide;
    if (op == "dissolve") return BlendMode::Dissolve;
    return std::nullopt;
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

// Os pixels de uma camada ou máscara. false = o arquivo dela falta ou está danificado; o que deu para
// ler antes do defeito fica na grade.
bool LoadKraPixels(const KraNode& node, const ZipArchive& zip, const std::string& doc_name,
                   KraColorSpace color_space, bool is_mask, const Canvas& canvas, SparseGrid& grid) {
    std::string filename = AttrStr(node, "filename");
    const ZipEntry* entry = FindKraLayerEntry(zip, doc_name, filename);
    if (entry == nullptr && is_mask) {
        filename += ".pixelselection";
        entry = FindKraLayerEntry(zip, doc_name, filename);
    }
    std::vector<uint8_t> raw;
    std::string err;
    if (entry == nullptr || !zip.Extract(*entry, raw, err)) {
        return false;
    }
    KraPlane plane;
    plane.offset_x = AttrInt(node, "x", 0);
    plane.offset_y = AttrInt(node, "y", 0);
    plane.canvas_w = canvas.Width();
    plane.canvas_h = canvas.Height();
    plane.color_space = color_space;
    plane.is_mask = is_mask;
    if (const ZipEntry* fill = FindKraLayerEntry(zip, doc_name, filename + ".defaultpixel")) {
        const SolidFill kind = is_mask ? SolidFill::Mask : SolidFill::Visible;
        if (!HasRoomForSolidFill(canvas, kind) || !zip.Extract(*fill, plane.default_pixel, err)) {
            return false;
        }
    }
    if (const ZipEntry* profile = is_mask ? nullptr : FindKraLayerEntry(zip, doc_name, filename + ".icc")) {
        std::vector<uint8_t> icc;
        plane.linear_light = zip.Extract(*profile, icc, err) && IccIsLinear(icc);
    }
    return DecodeKraLayerData(raw, plane, grid);
}

// Algum estilo de camada ligado? O Krita guarda os estilos num arquivo só, no formato do Photoshop.
bool HasActiveStyles(const ZipArchive& zip) {
    constexpr std::string_view kStylesFile = "/layerstyles.asl";
    for (const ZipEntry& entry : zip.Entries()) {
        std::vector<uint8_t> bytes;
        std::string err;
        if (std::string_view(entry.name).ends_with(kStylesFile) && zip.Extract(entry, bytes, err)) {
            return HasEnabledEffect(BigEndianCursor(bytes.data(), bytes.size()));
        }
    }
    return false;
}

void NoteStyle(const KraNode& node, bool styles_active, DrawLoadReport* report) {
    if (styles_active && report != nullptr && !AttrStr(node, "layerstyle").empty()) {
        report->unsupported_items.push_back(AttrStr(node, "name", TranslateUiText("Draw::UiText", "sem nome").c_str()) + TranslateUiText("Draw::UiText", " (estilo de camada)"));
    }
}

void NoteDamaged(const std::string& layer_name, const char* what, DrawLoadReport* report) {
    LOG_WARN("IO", "KRA: {} de '{}' ilegível", what, layer_name);
    if (report != nullptr) {
        report->damaged_items.push_back(layer_name + " (" + what + ")");
    }
}

void ApplyTransparencyMask(const KraNode& node,
                           const ZipArchive& zip,
                           const std::string& doc_name,
                           const Canvas& canvas,
                           Layer& target_layer,
                           DrawLoadReport* report) {
    if (LoadKraPixels(node, zip, doc_name, KraColorSpace::Alpha8, true, canvas, target_layer.MaskGrid())) {
        target_layer.EnableMask(true);
    } else {
        // Sem a máscara a camada aparece inteira: meia máscara esconderia pedaços ao acaso.
        target_layer.MaskGrid().Clear();
        NoteDamaged(target_layer.Name(), "máscara", report);
    }
}

void NoteUnsupported(const KraNode& node, const std::string& nodetype, DrawLoadReport* report) {
    if (report != nullptr) {
        report->unsupported_items.push_back(AttrStr(node, "name", TranslateUiText("Draw::UiText", "sem nome").c_str()) + " (" + KraNodeKindLabel(nodetype) + ")");
    }
}

// A primeira máscara de transparência vira a máscara da camada (F25); as outras ficam de fora.
void ImportKraMasks(const KraNode& masks, const ZipArchive& zip, const std::string& doc_name,
                    const Canvas& canvas, Layer& layer, DrawLoadReport* report) {
    bool has_mask = false;
    for (const KraNode& m : masks.children) {
        if (m.tag != "mask") continue;
        const std::string nodetype = AttrStr(m, "nodetype");
        if (nodetype == "transparencymask" && !has_mask) {
            ApplyTransparencyMask(m, zip, doc_name, canvas, layer, report);
            has_mask = true;
        } else {
            NoteUnsupported(m, nodetype, report);
        }
    }
}

// O modo da camada; o que não tem par abre como Normal e entra no aviso.
BlendMode ImportedBlendMode(const KraNode& node, const std::string& layer_name, DrawLoadReport* report) {
    const std::string op = AttrStr(node, "compositeop", "normal");
    const std::optional<BlendMode> mode = MapKraBlendMode(op);
    if (!mode && report != nullptr) {
        NoteMissingBlendMode(layer_name, op, *report);
    }
    return mode.value_or(BlendMode::Normal);
}

// "Herdar alfa" recorta por tudo o que está abaixo no mesmo grupo; a camada de recorte daqui, por uma
// base só. Com mais de uma camada abaixo, elas vão para uma pasta comum, que vira a base e não muda a imagem.
void GatherClippingBase(Canvas& canvas, int parent_folder_id) {
    std::vector<Layer*> below;
    size_t bases = 0;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        Layer* layer = canvas.GetLayer(i);
        if (layer->ParentFolderId() == parent_folder_id) {
            below.push_back(layer);
            bases += layer->IsClippingGroup() ? 0 : 1;
        }
    }
    if (bases < 2) {
        return;
    }
    auto folder = std::make_shared<Layer>(TranslateUiText("Draw::UiText", "Base do recorte"), LayerType::Folder);
    folder->SetId(canvas.NextLayerId());
    folder->SetParentFolderId(parent_folder_id);
    for (Layer* layer : below) {
        layer->SetParentFolderId(folder->Id());
    }
    canvas.InsertLayer(canvas.LayerCount(), folder);
}

void ImportKraLayersBottomToTop(const KraNode& layers_node,
                                const ZipArchive& zip,
                                const std::string& doc_name,
                                KraColorSpace doc_cs,
                                bool styles_active,
                                int parent_folder_id,
                                Canvas& canvas,
                                DrawLoadReport* report) {
    for (auto it = layers_node.children.rbegin(); it != layers_node.children.rend(); ++it) {
        const KraNode& node = *it;
        if (node.tag != "layer") continue;
        const std::string nodetype = AttrStr(node, "nodetype", "paintlayer");

        if (nodetype == "grouplayer") {
            const int folder_id = canvas.NextLayerId();
            if (const KraNode* child_layers = FindChildByTag(node, "layers")) {
                ImportKraLayersBottomToTop(*child_layers, zip, doc_name, doc_cs, styles_active, folder_id, canvas, report);
            }
            auto folder = std::make_shared<Layer>(AttrStr(node, "name", TranslateUiText("Draw::UiText", "Pasta").c_str()), LayerType::Folder);
            folder->SetId(folder_id);
            folder->SetParentFolderId(parent_folder_id);
            folder->SetOpacity(static_cast<float>(AttrInt(node, "opacity", kMaxAlpha)) / static_cast<float>(kMaxAlpha));
            folder->SetVisible(AttrInt(node, "visible", 1) != 0);
            folder->SetLocked(AttrInt(node, "locked", 0) != 0);
            folder->SetCollapsed(AttrInt(node, "collapsed", 0) != 0);
            const bool isolated = AttrInt(node, "passthrough", 0) == 0;
            folder->SetIsolated(isolated);
            if (isolated) {   // "passar através": o modo não vale, nem no Krita
                folder->SetBlendMode(ImportedBlendMode(node, folder->Name(), report));
            }
            canvas.InsertLayer(canvas.LayerCount(), folder);
            NoteStyle(node, styles_active, report);
            if (const KraNode* masks = FindChildByTag(node, "masks")) {
                ImportKraMasks(*masks, zip, doc_name, canvas, *folder, report);
            }
            continue;
        }

        if (nodetype != "paintlayer") {
            NoteUnsupported(node, nodetype, report);
            continue;
        }

        NoteStyle(node, styles_active, report);
        if (InheritsAlpha(node)) {
            GatherClippingBase(canvas, parent_folder_id);
        }
        LayerPtr layer = canvas.AddLayer(AttrStr(node, "name", TranslateUiText("Draw::UiText", "Camada").c_str()));
        layer->SetParentFolderId(parent_folder_id);
        layer->SetOpacity(static_cast<float>(AttrInt(node, "opacity", kMaxAlpha)) / static_cast<float>(kMaxAlpha));
        layer->SetVisible(AttrInt(node, "visible", 1) != 0);
        layer->SetLocked(AttrInt(node, "locked", 0) != 0);
        layer->SetLockTransparency(AttrInt(node, "alphalock", 0) != 0);
        layer->SetClippingGroup(InheritsAlpha(node));
        layer->SetBlendMode(ImportedBlendMode(node, layer->Name(), report));

        const std::string cs_name = AttrStr(node, "colorspacename");
        const KraColorSpace layer_cs = cs_name.empty() ? doc_cs : ParseKraColorSpace(cs_name);
        if (layer_cs == KraColorSpace::Unsupported) {
            if (report != nullptr) {
                report->unsupported_items.push_back(layer->Name() + TranslateUiText("Draw::UiText", " (cores em um formato que o DRAW não lê)"));
            }
        } else if (!LoadKraPixels(node, zip, doc_name, layer_cs, false, canvas, layer->Grid())) {
            NoteDamaged(layer->Name(), "camada", report);
        }

        if (const KraNode* masks = FindChildByTag(node, "masks")) {
            ImportKraMasks(*masks, zip, doc_name, canvas, *layer, report);
        }
    }
}

} // namespace

Status KraReader::LoadFromFile(const std::string& filepath, Canvas& out_canvas,
                               DrawLoadReport* report) {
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
        ImportKraLayersBottomToTop(*layers_node, zip, doc_name, doc_cs, HasActiveStyles(zip), 0, out_canvas,
                                   report);
    }
    if (out_canvas.LayerCount() == 0) {
        out_canvas.AddLayer(TranslateUiText("Draw::UiText", "Camada 1"));
    }

    out_canvas.SetActiveLayerIndex(out_canvas.LayerCount() - 1);
    out_canvas.SetModified(false);
    LOG_INFO("IO", "KRA carregado: {}x{} px, {} camada(s)", width, height, out_canvas.LayerCount());
    return Status::Success;
}

} // namespace Draw
