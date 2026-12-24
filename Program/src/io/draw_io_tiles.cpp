#include "draw_io_tiles.hpp"
#include "draw_format.hpp"
#include <zlib.h>
#include <cstring>

// Separado de draw_io.cpp (F21h) para o apêndice de umidade usar o mesmo codificador de ladrilho.

namespace Draw {

namespace {

constexpr int kDrawZlibCompressionLevel = 6;
constexpr uint32_t kDrawMaxCompressedTileBytes = 0x100000u;
constexpr size_t kQtCompressHeaderBytes = 4;

bool IsInsideSheet(const TileReadBudget& budget, int32_t tx, int32_t ty) noexcept {
    return tx >= 0 && ty >= 0 && tx < budget.cols && ty < budget.rows;
}

} // namespace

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

// Tile ilegivel NAO aborta a carga (o resto do documento e recuperavel), mas e CONTADO em
// `budget.dropped`: o chamador avisa o usuario em vez de abrir com pintura faltando em silencio.
Status ReadCompressedTileGrid(std::istream& file, SparseGrid& grid, uint32_t tile_count,
                              TileReadBudget& budget) {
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
            ++budget.dropped;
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
            ++budget.dropped;
            continue;
        }
        if (!IsInsideSheet(budget, tile_hdr.tx, tile_hdr.ty)) {
            if (budget.outside_left == 0) {
                ++budget.dropped;
                continue;
            }
            --budget.outside_left;
        }
        if (budget.tiles_left == 0) {
            return Status::CorruptedData;
        }
        --budget.tiles_left;
        Tile* tile = grid.GetOrCreateTile(tile_hdr.tx, tile_hdr.ty);
        std::memcpy(tile->Data(), raw_buffer.data(), Tile::BYTE_SIZE);
        tile->MarkDirty(true);
    }

    return Status::Success;
}

} // namespace Draw
