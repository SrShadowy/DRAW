#include "draw_io.hpp"
#include "draw_format.hpp"
#include "atomic_file.hpp"
#include "draw_io_linework.hpp"
#include "draw_io_linework_tangents.hpp"
#include "draw_io_tiles.hpp"
#include "draw_io_wet.hpp"
#include "draw_io_border.hpp"
#include "draw_io_mask.hpp"
#include "draw_io_isolated.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <new>
#include <sstream>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr uint32_t kDrawMaxLayers = 4096;   // o mesmo teto da sala
// Folga para tinta fora da folha, no documento inteiro: por camada, o dobro da folha; mais uma parte
// fixa, para a imagem grande colada numa folha pequena.
constexpr uint64_t kOutsideSheetsPerLayer = 2;
constexpr uint64_t kOutsideTilesBase = 1024;
// O documento que vem da rede ocupa no máximo isto depois de aberto.
constexpr uint64_t kMaxBufferDocumentBytes = 4ull << 30;

constexpr uint8_t kDrawFlagVisible = 0x01;
constexpr uint8_t kDrawFlagLocked = 0x02;
constexpr uint8_t kDrawFlagClipping = 0x04;
constexpr uint8_t kDrawFlagLockAlpha = 0x08;
constexpr uint8_t kDrawFlagHasMask = 0x10;
constexpr uint8_t kDrawFlagCollapsed = 0x20;
constexpr uint8_t kDrawFlagLayerColor = 0x40;
// F23c: o último bit livre. Leitores anteriores mascaram só os bits que conhecem: abrem o arquivo
// sem a marca, sem recusar nada (por isso não há troca de versão).
constexpr uint8_t kDrawFlagReference = 0x80;

std::vector<std::pair<int32_t, int32_t>> CollectNonEmptyTiles(const SparseGrid& grid) {
    std::vector<std::pair<int32_t, int32_t>> coords;
    grid.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
        if (!tile.IsCompletelyTransparent()) {
            coords.emplace_back(tx, ty);
        }
    });
    // Mudança de escrita do formato base (declarada no relatório): a ordem dos tiles no arquivo
    // não é semântica para o leitor, então ordenar torna o .draw independente da implementação
    // de unordered_map (libstdc++ / libc++ / MSVC). Leitor v1 continua aceitando qualquer ordem.
    std::sort(coords.begin(), coords.end());
    return coords;
}

uint8_t BuildLayerFlags(const Layer& layer) noexcept {
    uint8_t flags = 0;
    if (layer.IsVisible()) {
        flags |= kDrawFlagVisible;
    }
    if (layer.IsLocked()) {
        flags |= kDrawFlagLocked;
    }
    if (layer.IsClippingGroup()) {
        flags |= kDrawFlagClipping;
    }
    if (layer.IsLockTransparency()) {
        flags |= kDrawFlagLockAlpha;
    }
    if (layer.HasMask()) {
        flags |= kDrawFlagHasMask;
    }
    if (layer.IsCollapsed()) {
        flags |= kDrawFlagCollapsed;
    }
    if (layer.HasLayerColor()) {
        flags |= kDrawFlagLayerColor;
    }
    if (layer.IsReference()) {
        flags |= kDrawFlagReference;
    }
    return flags;
}

void ApplyLayerFlags(Layer& layer, uint8_t flags) noexcept {
    layer.SetVisible((flags & kDrawFlagVisible) != 0);
    layer.SetLocked((flags & kDrawFlagLocked) != 0);
    layer.SetClippingGroup((flags & kDrawFlagClipping) != 0);
    layer.SetLockTransparency((flags & kDrawFlagLockAlpha) != 0);
    layer.EnableMask((flags & kDrawFlagHasMask) != 0);
    layer.SetCollapsed((flags & kDrawFlagCollapsed) != 0);
    layer.SetLayerColorEnabled((flags & kDrawFlagLayerColor) != 0);
    layer.SetReference((flags & kDrawFlagReference) != 0);
}

void WriteLayerRecord(std::ostream& file, const Layer& layer) {
    const auto active_tiles = CollectNonEmptyTiles(layer.Grid());
    const auto active_mask_tiles = layer.HasMask()
        ? CollectNonEmptyTiles(layer.MaskGrid())
        : std::vector<std::pair<int32_t, int32_t>>{};

    DrawLayerHeader layer_hdr{};
    layer_hdr.id = layer.Id();
    layer_hdr.parent_folder_id = layer.ParentFolderId();
    layer_hdr.layer_type = static_cast<uint8_t>(layer.Type());
    layer_hdr.blend_mode = static_cast<uint8_t>(layer.Mode());
    layer_hdr.opacity = layer.Opacity();
    layer_hdr.flags = BuildLayerFlags(layer);
    layer_hdr.color_tag = layer.ColorTag();
    layer_hdr.name_length = static_cast<uint16_t>(layer.Name().size());
    layer_hdr.tile_count = static_cast<uint32_t>(active_tiles.size());
    layer_hdr.mask_tile_count = static_cast<uint32_t>(active_mask_tiles.size());

    file.write(reinterpret_cast<const char*>(&layer_hdr), sizeof(DrawLayerHeader));
    if (layer_hdr.name_length > 0) {
        file.write(layer.Name().data(), layer_hdr.name_length);
    }

    if (layer.HasLayerColor()) {
        const Color32 lc = layer.LayerColor();
        const Color32 sc = layer.SubColor();
        file.write(reinterpret_cast<const char*>(&lc), sizeof(Color32));
        file.write(reinterpret_cast<const char*>(&sc), sizeof(Color32));
    }

    WriteCompressedTileGrid(file, layer.Grid(), active_tiles);
    WriteCompressedTileGrid(file, layer.MaskGrid(), active_mask_tiles);
}

Status ReadLayerRecord(std::istream& file, uint32_t layer_index, Canvas& out_canvas,
                       TileReadBudget& budget) {
    DrawLayerHeader layer_hdr{};
    file.read(reinterpret_cast<char*>(&layer_hdr), sizeof(DrawLayerHeader));
    if (!file.good()) {
        return Status::CorruptedData;
    }

    std::string layer_name;
    if (layer_hdr.name_length > 0) {
        std::vector<char> name_buf(layer_hdr.name_length);
        file.read(name_buf.data(), layer_hdr.name_length);
        if (!file.good()) {
            return Status::CorruptedData;
        }
        layer_name.assign(name_buf.data(), layer_hdr.name_length);
    } else {
        layer_name = TranslateUiText("Draw::UiText", "Camada ") + std::to_string(layer_index + 1);
    }

    // layer_type == 1 NÃO promove sozinho: a F8c já gravava 1 com tiles achatados e SEM apêndice.
    // Promover aqui criaria uma Linework de modelo vazio e apagaria esses pixels no próximo save.
    // Só o apêndice (ReadLineworkChunk) pode promover, declarando explicitamente o layer_id.
    const LayerType ltype = (layer_hdr.layer_type == 2) ? LayerType::Folder : LayerType::Raster;
    LayerPtr layer = std::make_shared<Layer>(layer_name, ltype);
    layer->SetId(layer_hdr.id);
    out_canvas.InsertLayer(out_canvas.LayerCount(), layer);

    layer->SetParentFolderId(layer_hdr.parent_folder_id);
    layer->SetBlendMode(static_cast<BlendMode>(layer_hdr.blend_mode));
    layer->SetOpacity(layer_hdr.opacity);
    ApplyLayerFlags(*layer, layer_hdr.flags);
    layer->SetColorTag(layer_hdr.color_tag);

    if (layer->HasLayerColor()) {
        Color32 lc{};
        Color32 sc{};
        file.read(reinterpret_cast<char*>(&lc), sizeof(Color32));
        file.read(reinterpret_cast<char*>(&sc), sizeof(Color32));
        if (!file.good()) {
            return Status::CorruptedData;
        }
        layer->SetLayerColor(lc);
        layer->SetSubColor(sc);
    }

    Status status = ReadCompressedTileGrid(file, layer->Grid(), layer_hdr.tile_count, budget);
    if (!IsOk(status)) {
        return status;
    }

    return ReadCompressedTileGrid(file, layer->MaskGrid(), layer_hdr.mask_tile_count, budget);
}

// Corpo unico do formato: arquivo e memoria passam pelo MESMO codigo (F14/C0), sem um segundo
// serializador que poderia divergir.
Status WriteCanvas(std::ostream& file, const Canvas& canvas) {
    DrawFileHeader header{};
    std::memcpy(header.magic, DRAW_MAGIC, sizeof(header.magic));
    header.version = DRAW_VERSION;
    header.width = static_cast<uint32_t>(canvas.Width());
    header.height = static_cast<uint32_t>(canvas.Height());
    header.dpi = canvas.DPI();

    const Color32 paper = canvas.PaperColor();
    header.paper_r = paper.r;
    header.paper_g = paper.g;
    header.paper_b = paper.b;
    header.paper_a = paper.a;
    header.layer_count = static_cast<uint32_t>(canvas.LayerCount());
    header.active_layer = static_cast<uint32_t>(canvas.ActiveLayerIndex());

    file.write(reinterpret_cast<const char*>(&header), sizeof(DrawFileHeader));
    if (!file.good()) {
        return Status::IOError;
    }

    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer) {
            WriteLayerRecord(file, *layer);
        }
    }
    const Status linework_status = WriteLineworkChunk(file, canvas);
    if (!IsOk(linework_status)) {
        return linework_status;
    }
    const Status wet_status = WriteWetChunk(file, canvas);
    if (!IsOk(wet_status)) {
        return wet_status;
    }
    // Cada apêndice precisa dos anteriores, mesmo vazios.
    const bool has_tangents = HasFixedTangents(canvas);
    const bool has_isolated = has_tangents || HasIsolatedFolder(canvas);
    const Status border_status = WriteBorderChunk(file, canvas, HasInactiveMask(canvas) || has_isolated);
    if (!IsOk(border_status)) {
        return border_status;
    }
    const Status mask_status = WriteMaskOffChunk(file, canvas, has_isolated);
    if (!IsOk(mask_status)) {
        return mask_status;
    }
    const Status isolated_status = WriteIsolatedChunk(file, canvas, has_tangents);
    if (!IsOk(isolated_status)) {
        return isolated_status;
    }
    const Status tangent_status = WriteLineworkTangentChunk(file, canvas);
    if (!IsOk(tangent_status)) {
        return tangent_status;
    }
    return file.good() ? Status::Success : Status::IOError;
}

bool IsPlausibleHeader(const DrawFileHeader& header) noexcept {
    constexpr uint32_t kMinSide = static_cast<uint32_t>(kMinCanvasDimensionPx);
    constexpr uint32_t kMaxSide = static_cast<uint32_t>(kMaxCanvasDimensionPx);
    return header.width >= kMinSide && header.width <= kMaxSide &&
           header.height >= kMinSide && header.height <= kMaxSide &&
           header.layer_count <= kDrawMaxLayers;
}

TileReadBudget BudgetFor(const Canvas& canvas, uint32_t layer_count, uint64_t max_tiles) noexcept {
    TileReadBudget budget;
    budget.cols = (canvas.Width() + Tile::SIZE - 1) / Tile::SIZE;
    budget.rows = (canvas.Height() + Tile::SIZE - 1) / Tile::SIZE;
    const uint64_t sheet = static_cast<uint64_t>(budget.cols) * static_cast<uint64_t>(budget.rows);
    budget.outside_left = kOutsideTilesBase + kOutsideSheetsPerLayer * sheet * layer_count;
    budget.tiles_left = max_tiles;
    return budget;
}

Status ReadCanvas(std::istream& file, Canvas& out_canvas, DrawLoadReport* report, uint64_t max_tiles) {
    DrawFileHeader header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(DrawFileHeader));
    if (file.gcount() != sizeof(DrawFileHeader)) {
        return Status::CorruptedData;
    }

    if (std::memcmp(header.magic, DRAW_MAGIC, 15) != 0 || header.version != DRAW_VERSION) {
        return Status::UnsupportedVersion;
    }
    if (!IsPlausibleHeader(header)) {
        return Status::CorruptedData;
    }

    out_canvas = Canvas(header.width, header.height, header.dpi);
    out_canvas.SetPaperColor(Color32(header.paper_r, header.paper_g, header.paper_b, header.paper_a));
    out_canvas.ClearLayers();

    TileReadBudget budget = BudgetFor(out_canvas, header.layer_count, max_tiles);
    for (uint32_t i = 0; i < header.layer_count; ++i) {
        const Status status = ReadLayerRecord(file, i, out_canvas, budget);
        if (!IsOk(status)) {
            return status;
        }
    }

    out_canvas.RebuildIdIndexMap();
    const Status linework_status = ReadLineworkChunk(file, out_canvas);
    if (!IsOk(linework_status)) {
        return linework_status;
    }
    const Status wet_status = ReadWetChunk(file, out_canvas, budget);
    if (!IsOk(wet_status)) {
        return wet_status;
    }
    const Status border_status = ReadBorderChunk(file, out_canvas);
    if (!IsOk(border_status)) {
        return border_status;
    }
    const Status mask_status = ReadMaskOffChunk(file, out_canvas);
    if (!IsOk(mask_status)) {
        return mask_status;
    }
    const Status isolated_status = ReadIsolatedChunk(file, out_canvas);
    if (!IsOk(isolated_status)) {
        return isolated_status;
    }
    const Status tangent_status = ReadLineworkTangentChunk(file, out_canvas);
    if (!IsOk(tangent_status)) {
        return tangent_status;
    }
    if (header.active_layer < out_canvas.LayerCount()) {
        out_canvas.SetActiveLayerIndex(header.active_layer);
    }
    if (report) {
        report->dropped_tiles = budget.dropped;
    }
    return Status::Success;
}

} // namespace

Status DrawIO::Save(const std::string& filepath, const Canvas& canvas) {
    AtomicFileWriter writer(filepath);
    if (!writer.IsOpen()) {
        return Status::IOError;
    }
    const Status status = WriteCanvas(writer.Stream(), canvas);
    if (!IsOk(status)) {
        writer.Abort();
        return status;
    }
    return writer.Commit();
}

Status DrawIO::Load(const std::string& filepath, Canvas& out_canvas, DrawLoadReport* report) {
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        return Status::IOError;
    }
    try {
        return ReadCanvas(file, out_canvas, report, TileReadBudget::kUnlimited);
    } catch (const std::bad_alloc&) {
        return Status::CorruptedData;   // o arquivo pede mais memória do que existe
    }
}

Status DrawIO::SaveToBuffer(const Canvas& canvas, std::vector<uint8_t>& out_bytes) {
    std::ostringstream stream(std::ios::binary);
    const Status status = WriteCanvas(stream, canvas);
    if (!IsOk(status)) {
        return status;
    }
    const std::string bytes = std::move(stream).str();
    out_bytes.assign(bytes.begin(), bytes.end());
    return Status::Success;
}

Status DrawIO::LoadFromBuffer(const uint8_t* data, size_t size, Canvas& out_canvas,
                              DrawLoadReport* report) {
    if (!data && size > 0) {
        return Status::InvalidParam;
    }
    try {
        std::istringstream stream(std::string(reinterpret_cast<const char*>(data), size), std::ios::binary);
        return ReadCanvas(stream, out_canvas, report, kMaxBufferDocumentBytes / Tile::BYTE_SIZE);
    } catch (const std::bad_alloc&) {
        return Status::CorruptedData;
    }
}

} // namespace Draw
