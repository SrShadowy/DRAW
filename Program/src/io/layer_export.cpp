#include "layer_export.hpp"
#include "image_exporter.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <set>

namespace Draw {

namespace {

constexpr char kFolderSeparator[] = " - ";
constexpr char kDefaultStem[] = "Camada";
constexpr unsigned char kFirstPrintable = 0x20;

// "Pasta - Subpasta - Camada", da pasta mais de fora para dentro.
std::string PrefixedName(const Canvas& canvas, const Layer& layer) {
    std::string name = layer.Name();
    int parent = layer.ParentFolderId();
    for (int depth = 0; parent != 0 && depth < kMaxFolderDepth; ++depth) {
        const Layer* folder = canvas.FindLayerById(parent);
        if (!folder) {
            break;
        }
        name = folder->Name() + kFolderSeparator + name;
        parent = folder->ParentFolderId();
    }
    return name;
}

bool Wanted(const Canvas& canvas, const Layer& layer, LayerExportScope scope, const std::vector<int>& selected_ids) {
    if (scope == LayerExportScope::All) {
        return true;
    }
    if (scope == LayerExportScope::Visible) {
        return IsLayerEffectivelyVisible(canvas, layer);
    }
    for (const int id : selected_ids) {
        if (id == layer.Id() || IsInsideFolder(canvas, layer, id)) {
            return true;
        }
    }
    return false;
}

} // namespace

std::string SanitizeFileStem(const std::string& name) {
    static const std::string kForbidden = "/\\:*?\"<>|";
    std::string out;
    out.reserve(name.size());
    for (const char c : name) {
        const bool control = static_cast<unsigned char>(c) < kFirstPrintable;
        out.push_back((control || kForbidden.find(c) != std::string::npos) ? '_' : c);
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) {
        out.pop_back();
    }
    return out.empty() ? std::string(kDefaultStem) : out;
}

std::vector<LayerExportEntry> PlanLayerExport(const Canvas& canvas, LayerExportScope scope,
                                              const std::vector<int>& selected_ids) {
    std::vector<LayerExportEntry> entries;
    std::set<std::string> taken;
    for (size_t index = 0; index < canvas.LayerCount(); ++index) {
        const Layer* layer = canvas.GetLayer(index);
        if (!layer || layer->Type() == LayerType::Folder || !Wanted(canvas, *layer, scope, selected_ids)) {
            continue;
        }
        std::string name = SanitizeFileStem(PrefixedName(canvas, *layer));
        // Nome repetido ganha o id da camada: estável entre exportações do mesmo documento.
        if (taken.count(name) != 0) {
            name += "_" + std::to_string(layer->Id());
        }
        taken.insert(name);
        entries.push_back({layer->Id(), name});
    }
    return entries;
}

RasterImageBuffer RenderLayerToRgba(const Canvas& canvas, int layer_id, bool with_paper) {
    Canvas alone(canvas.Width(), canvas.Height(), canvas.DPI());
    alone.SetPaperColor(canvas.PaperColor());
    const Layer* source = canvas.FindLayerById(layer_id);
    if (source) {
        const EffectiveLayerState state = ResolveEffectiveLayerState(canvas, *source);
        std::shared_ptr<Layer> copy = source->CloneSharingTiles();
        copy->SetParentFolderId(0);
        copy->SetVisible(true);
        copy->SetOpacity(state.opacity);
        copy->SetBlendMode(BlendMode::Normal);
        copy->SetClippingGroup(false);
        alone.InsertLayer(alone.LayerCount(), copy);
    }
    // O canvas novo nasce com uma camada vazia; só a cópia fica.
    while (alone.LayerCount() > 1) {
        alone.RemoveLayer(0);
    }
    return ImageExporter::RenderToRgba(alone, with_paper);
}

const char* ExportExtension(ExportFormat format) noexcept {
    switch (format) {
    case ExportFormat::Jpeg:
        return ".jpg";
    case ExportFormat::Bmp:
        return ".bmp";
    case ExportFormat::Png:
        break;
    }
    return ".png";
}

std::vector<std::string> LayerExportPaths(const std::vector<LayerExportEntry>& entries, const std::string& folder,
                                          const std::string& prefix, ExportFormat format) {
    std::vector<std::string> paths;
    paths.reserve(entries.size());
    const std::string lead = prefix.empty() ? std::string() : SanitizeFileStem(prefix) + "_";
    // Caminhos em UTF-8 com '/', como o resto do app (o codificador do Qt aceita '/' no Windows).
    std::string base = folder;
    while (!base.empty() && (base.back() == '/' || base.back() == '\\')) {
        base.pop_back();
    }
    for (const LayerExportEntry& entry : entries) {
        paths.push_back(base + "/" + lead + entry.name + ExportExtension(format));
    }
    return paths;
}

LayerExportResult ExportLayersToFolder(const Canvas& canvas, const std::vector<LayerExportEntry>& entries,
                                       const std::string& folder, const std::string& prefix, ExportFormat format,
                                       bool transparent) {
    LayerExportResult result;
    const bool with_paper = !(transparent && FormatKeepsAlpha(format));
    const std::vector<std::string> paths = LayerExportPaths(entries, folder, prefix, format);
    for (size_t i = 0; i < entries.size(); ++i) {
        const RasterImageBuffer image = RenderLayerToRgba(canvas, entries[i].layer_id, with_paper);
        if (EncodeRasterImageFile(paths[i], image)) {
            ++result.written;
        } else {
            result.failed.push_back(paths[i]);
        }
    }
    return result;
}

} // namespace Draw
