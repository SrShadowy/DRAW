#include "draw_io_wet.hpp"
#include "draw_io_linework.hpp"
#include "draw_format.hpp"
#include "draw_io_tiles.hpp"
#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

namespace Draw {

namespace {

using TileCoords = std::vector<std::pair<int32_t, int32_t>>;

bool TileHasWetCell(const Tile& tile, uint32_t now) {
    const Color32* data = tile.Data();
    for (int32_t i = 0; i < Tile::SIZE * Tile::SIZE; ++i) {
        if (IsWetCell(data[i], now)) {
            return true;
        }
    }
    return false;
}

// Ladrilhos com alguma célula ainda molhada, em ordem (o arquivo não depende da ordem do mapa).
TileCoords WetTileCoords(const SparseGrid& grid, uint32_t now) {
    TileCoords coords;
    grid.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
        if (TileHasWetCell(tile, now)) {
            coords.emplace_back(tx, ty);
        }
    });
    std::sort(coords.begin(), coords.end());
    return coords;
}

bool HasLineworkLayer(const Canvas& canvas) {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->IsLinework() && layer->Linework()) {
            return true;
        }
    }
    return false;
}

} // namespace

bool HasWetContent(const Canvas& canvas) noexcept {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer) {
            continue;
        }
        const uint32_t now = canvas.WetClock();
        bool found = false;
        layer->WetGrid().ForEachTileConst([&](int32_t, int32_t, const Tile& tile) {
            if (TileHasWetCell(tile, now)) {
                found = true;
            }
        });
        if (found) {
            return true;
        }
    }
    return false;
}

Status WriteEmptyWetChunk(std::ostream& file, const Canvas& canvas) {
    DrawWetChunkHeader hdr{};
    std::memcpy(hdr.magic, DRAW_WET_MAGIC, sizeof(hdr.magic));
    hdr.version = DRAW_WET_VERSION;
    hdr.wet_clock = canvas.WetClock();
    hdr.layer_count = 0;
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    return file.good() ? Status::Success : Status::IOError;
}

Status WriteWetChunk(std::ostream& file, const Canvas& canvas) {
    const uint32_t now = canvas.WetClock();
    std::vector<std::pair<const Layer*, TileCoords>> wet_layers;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer || layer->WetGrid().ActiveTileCount() == 0) {
            continue;
        }
        TileCoords coords = WetTileCoords(layer->WetGrid(), now);
        if (!coords.empty()) {
            wet_layers.emplace_back(layer, std::move(coords));
        }
    }
    if (wet_layers.empty()) {
        return Status::Success;
    }
    if (!HasLineworkLayer(canvas)) {
        if (!IsOk(WriteEmptyLineworkChunk(file))) {
            return Status::IOError;
        }
    }

    DrawWetChunkHeader hdr{};
    std::memcpy(hdr.magic, DRAW_WET_MAGIC, sizeof(hdr.magic));
    hdr.version = DRAW_WET_VERSION;
    hdr.wet_clock = now;
    hdr.layer_count = static_cast<uint32_t>(wet_layers.size());
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    for (const auto& [layer, coords] : wet_layers) {
        DrawWetLayerHeader layer_hdr{};
        layer_hdr.layer_id = layer->Id();
        layer_hdr.tile_count = static_cast<uint32_t>(coords.size());
        file.write(reinterpret_cast<const char*>(&layer_hdr), sizeof(layer_hdr));
        WriteCompressedTileGrid(file, layer->WetGrid(), coords);
    }
    return file.good() ? Status::Success : Status::IOError;
}

Status ReadWetChunk(std::istream& file, Canvas& out_canvas, TileReadBudget& budget) {
    DrawWetChunkHeader hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    const bool ours = file.gcount() == static_cast<std::streamsize>(sizeof(hdr)) &&
                      std::memcmp(hdr.magic, DRAW_WET_MAGIC, sizeof(hdr.magic)) == 0 &&
                      hdr.version == DRAW_WET_VERSION;
    if (!ours) {
        file.clear();
        return Status::Success;   // a umidade é passageira: sem ela, o documento abre seco
    }
    if (hdr.layer_count > out_canvas.LayerCount()) {
        return Status::CorruptedData;
    }
    out_canvas.SetWetClock(hdr.wet_clock);
    const uint32_t dropped_before = budget.dropped;
    for (uint32_t i = 0; i < hdr.layer_count; ++i) {
        DrawWetLayerHeader layer_hdr{};
        file.read(reinterpret_cast<char*>(&layer_hdr), sizeof(layer_hdr));
        if (!file.good() || layer_hdr.tile_count > DRAW_WET_MAX_TILES_PER_LAYER) {
            return Status::CorruptedData;
        }
        Layer* layer = out_canvas.FindLayerById(layer_hdr.layer_id);
        SparseGrid discard;
        SparseGrid& target = layer ? layer->WetGrid() : discard;
        const Status status = ReadCompressedTileGrid(file, target, layer_hdr.tile_count, budget);
        if (!IsOk(status)) {
            return status;
        }
        target.PruneEmptyTiles();
    }
    budget.dropped = dropped_before;   // ladrilho de umidade perdido só seca aquele pedaço: não avisa
    return Status::Success;
}

} // namespace Draw
