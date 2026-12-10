#include "draw_io.hpp"
#include "draw_format.hpp"
#include "atomic_file.hpp"
#include "draw_io_linework.hpp"
#include <zlib.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr int kDrawZlibCompressionLevel = 6;
constexpr uint32_t kDrawMaxCompressedTileBytes = 0x100000u;
constexpr size_t kQtCompressHeaderBytes = 4;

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

void WriteCompressedTileGrid(
    std::ostream& file,
    const SparseGrid& grid,
    const std::vector<std::pair<int32_t, int32_t>>& coords
) {
    const uLong raw_bytes = static_cast<uLong>(Tile::BYTE_SIZE);
    const uLong bound_bytes = compressBound(raw_bytes);
    std::vector<uint8_t> comp_buf(kQtCompressHeaderBytes + bound_bytes);

    comp_buf[0] = static_cast<uint8_t>((raw_bytes >> 24) & 0xFFu);
    comp_buf[1] = static_cast<uint8_t>((raw_bytes >> 16) & 0xFFu);
    comp_buf[2] = static_cast<uint8_t>((raw_bytes >> 8) & 0xFFu);
    comp_buf[3] = static_cast<uint8_t>(raw_bytes & 0xFFu);

    for (const auto& [tx, ty] : coords) {
        const Tile* tile = grid.GetTile(tx, ty);
        if (!tile) {
            continue;
        }

        uLongf comp_len = bound_bytes;
        const int z_res = compress2(
            comp_buf.data() + kQtCompressHeaderBytes,
            &comp_len,
            reinterpret_cast<const Bytef*>(tile->Data()),
            raw_bytes,
            kDrawZlibCompressionLevel
        );
        if (z_res != Z_OK) {
            continue;
        }

        const uint32_t total_comp_size = static_cast<uint32_t>(kQtCompressHeaderBytes + comp_len);
        DrawTileHeader tile_hdr{};
        tile_hdr.tx = tx;
        tile_hdr.ty = ty;
        tile_hdr.raw_size = static_cast<uint32_t>(Tile::BYTE_SIZE);
        tile_hdr.compressed_size = total_comp_size;

        file.write(reinterpret_cast<const char*>(&tile_hdr), sizeof(DrawTileHeader));
        file.write(reinterpret_cast<const char*>(comp_buf.data()), total_comp_size);
    }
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

// Tile ilegivel NAO aborta a carga (o resto do documento e recuperavel), mas e CONTADO em
// `dropped`: o chamador avisa o usuario em vez de abrir com pintura faltando em silencio.
Status ReadCompressedTileGrid(std::istream& file, SparseGrid& grid, uint32_t tile_count,
                              uint32_t& dropped) {
    std::vector<uint8_t> comp_buffer;
    std::vector<uint8_t> raw_buffer(Tile::BYTE_SIZE);

    for (uint32_t t = 0; t < tile_count; ++t) {
        DrawTileHeader tile_hdr{};
        file.read(reinterpret_cast<char*>(&tile_hdr), sizeof(DrawTileHeader));
        if (!file.good()) {
            return Status::CorruptedData;
        }

        if (tile_hdr.compressed_size <= kQtCompressHeaderBytes
            || tile_hdr.compressed_size > kDrawMaxCompressedTileBytes) {
            return Status::CorruptedData;
        }

        comp_buffer.resize(tile_hdr.compressed_size);
        file.read(reinterpret_cast<char*>(comp_buffer.data()), tile_hdr.compressed_size);
        if (!file.good()) {
            return Status::CorruptedData;
        }

        const uint32_t expected_size =
            (static_cast<uint32_t>(comp_buffer[0]) << 24)
            | (static_cast<uint32_t>(comp_buffer[1]) << 16)
            | (static_cast<uint32_t>(comp_buffer[2]) << 8)
            | static_cast<uint32_t>(comp_buffer[3]);
        if (expected_size != Tile::BYTE_SIZE) {
            ++dropped;
            continue;
        }

        uLongf raw_len = static_cast<uLongf>(Tile::BYTE_SIZE);
        const int z_res = uncompress(
            raw_buffer.data(),
            &raw_len,
            comp_buffer.data() + kQtCompressHeaderBytes,
            static_cast<uLong>(tile_hdr.compressed_size - kQtCompressHeaderBytes)
        );

        if (z_res != Z_OK || raw_len != Tile::BYTE_SIZE) {
            ++dropped;
            continue;
        }
        Tile* tile = grid.GetOrCreateTile(tile_hdr.tx, tile_hdr.ty);
        std::memcpy(tile->Data(), raw_buffer.data(), Tile::BYTE_SIZE);
        tile->MarkDirty(true);
    }

    return Status::Success;
}

Status ReadLayerRecord(std::istream& file, uint32_t layer_index, Canvas& out_canvas,
                       uint32_t& dropped) {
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
        layer_name = "Camada " + std::to_string(layer_index + 1);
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

    Status status = ReadCompressedTileGrid(file, layer->Grid(), layer_hdr.tile_count, dropped);
    if (!IsOk(status)) {
        return status;
    }

    return ReadCompressedTileGrid(file, layer->MaskGrid(), layer_hdr.mask_tile_count, dropped);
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
    return file.good() ? Status::Success : Status::IOError;
}

Status ReadCanvas(std::istream& file, Canvas& out_canvas, DrawLoadReport* report) {
    DrawFileHeader header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(DrawFileHeader));
    if (file.gcount() != sizeof(DrawFileHeader)) {
        return Status::CorruptedData;
    }

    if (std::memcmp(header.magic, DRAW_MAGIC, 15) != 0 || header.version != DRAW_VERSION) {
        return Status::UnsupportedVersion;
    }

    out_canvas = Canvas(header.width, header.height, header.dpi);
    out_canvas.SetPaperColor(Color32(header.paper_r, header.paper_g, header.paper_b, header.paper_a));
    out_canvas.ClearLayers();

    uint32_t dropped = 0;
    for (uint32_t i = 0; i < header.layer_count; ++i) {
        const Status status = ReadLayerRecord(file, i, out_canvas, dropped);
        if (!IsOk(status)) {
            return status;
        }
    }

    out_canvas.RebuildIdIndexMap();
    const Status linework_status = ReadLineworkChunk(file, out_canvas);
    if (!IsOk(linework_status)) {
        return linework_status;
    }
    if (header.active_layer < out_canvas.LayerCount()) {
        out_canvas.SetActiveLayerIndex(header.active_layer);
    }
    if (report) {
        report->dropped_tiles = dropped;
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
    return ReadCanvas(file, out_canvas, report);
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
    std::istringstream stream(std::string(reinterpret_cast<const char*>(data), size), std::ios::binary);
    return ReadCanvas(stream, out_canvas, report);
}

} // namespace Draw
