#include "coop_tiles.hpp"

#include <algorithm>
#include <thread>
#include <utility>
#include <zlib.h>

namespace Draw::Coop {

namespace {
// Nivel rapido: o tile vai para a rede a cada traco; taxa de compressao importa menos que latencia.
constexpr int kTileZlibLevel = 1;
constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;
constexpr int kBitsPerByte = 8;
// A diferença só vai quando mudou no máximo 1/2 dos bytes do ladrilho: acima disso ela não fica
// menor que o ladrilho inteiro de forma confiável.
constexpr size_t kDiffMaxChangedDivisor = 2;
constexpr int kMaxEncodeThreads = 8;

const uint8_t* PixelBytes(const Tile& tile) noexcept {
    return reinterpret_cast<const uint8_t*>(tile.Data());
}

// XOR dos dois ladrilhos em `delta`; devolve quantos bytes mudaram.
size_t XorTiles(const Tile& tile, const Tile& previous, Bytes& delta) {
    delta.resize(Tile::BYTE_SIZE);
    const uint8_t* now = PixelBytes(tile);
    const uint8_t* was = PixelBytes(previous);
    size_t changed = 0;
    for (size_t i = 0; i < Tile::BYTE_SIZE; ++i) {
        delta[i] = now[i] ^ was[i];
        changed += delta[i] != 0 ? 1 : 0;
    }
    return changed;
}

bool Deflate(const uint8_t* raw, Bytes& data) {
    uLongf len = compressBound(static_cast<uLong>(Tile::BYTE_SIZE));
    data.resize(len);
    const int z = compress2(data.data(), &len, raw, static_cast<uLong>(Tile::BYTE_SIZE), kTileZlibLevel);
    data.resize(z == Z_OK ? len : 0);
    return z == Z_OK;
}

void MixU32(uint64_t& h, uint32_t v) noexcept {
    for (size_t i = 0; i < sizeof(v); ++i) {
        h ^= static_cast<uint8_t>(v >> (i * kBitsPerByte));
        h *= kFnvPrime;
    }
}
} // namespace

void EncodeTilePayload(const Tile* tile, TileEncoding& encoding, Bytes& data) {
    data.clear();
    if (!tile || tile->IsCompletelyTransparent()) {
        encoding = TileEncoding::Empty;
        return;
    }
    uLongf len = compressBound(static_cast<uLong>(Tile::BYTE_SIZE));
    data.resize(len);
    const int z = compress2(data.data(), &len, reinterpret_cast<const Bytef*>(tile->Data()),
                            static_cast<uLong>(Tile::BYTE_SIZE), kTileZlibLevel);
    if (z != Z_OK) {
        data.clear();
        encoding = TileEncoding::Empty;
        return;
    }
    data.resize(len);
    encoding = TileEncoding::Zlib;
}

void EncodeCommitPixels(const Tile* tile, const Tile* previous, CommitTileMsg& msg) {
    msg.content_crc = 0;
    if (!tile || tile->IsCompletelyTransparent() || !previous) {
        EncodeTilePayload(tile, msg.encoding, msg.data);
        return;
    }
    Bytes delta;
    const size_t changed = XorTiles(*tile, *previous, delta);
    if (changed * kDiffMaxChangedDivisor > Tile::BYTE_SIZE || !Deflate(delta.data(), msg.data)) {
        EncodeTilePayload(tile, msg.encoding, msg.data);
        return;
    }
    msg.encoding = TileEncoding::ZlibXor;
    msg.content_crc = TileCrc32(*tile);
}

void EncodeSmallestPixels(const Tile* tile, const Tile* previous, TileEncoding& encoding, Bytes& data,
                          uint32_t& content_crc) {
    content_crc = 0;
    EncodeTilePayload(tile, encoding, data);
    if (encoding == TileEncoding::Empty || !previous) {
        return;
    }
    Bytes delta;
    Bytes packed;
    XorTiles(*tile, *previous, delta);
    if (Deflate(delta.data(), packed) && packed.size() < data.size()) {
        data = std::move(packed);
        encoding = TileEncoding::ZlibXor;
        content_crc = TileCrc32(*tile);
    }
}

int EncodeThreads() {
    static const int threads =
        std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, kMaxEncodeThreads);
    return threads;
}

void ApplyTileDiff(Tile& diff, const Tile* base) noexcept {
    if (!base) {
        return;   // base vazia: a diferença já é o conteúdo
    }
    auto* out = reinterpret_cast<uint8_t*>(diff.Data());
    const uint8_t* was = PixelBytes(*base);
    for (size_t i = 0; i < Tile::BYTE_SIZE; ++i) {
        out[i] ^= was[i];
    }
}

uint32_t TileCrc32(const Tile& tile) noexcept {
    return static_cast<uint32_t>(crc32(0L, PixelBytes(tile), static_cast<uInt>(Tile::BYTE_SIZE)));
}

bool DecodeTilePayload(TileEncoding encoding, const Bytes& data, Tile& out) {
    if (encoding == TileEncoding::Empty) {
        out.Clear();
        out.MarkDirty(true);
        return data.empty();
    }
    if (encoding != TileEncoding::Zlib || data.empty()) {
        return false;
    }
    uLongf raw_len = static_cast<uLongf>(Tile::BYTE_SIZE);
    const int z = uncompress(reinterpret_cast<Bytef*>(out.Data()), &raw_len, data.data(),
                             static_cast<uLong>(data.size()));
    out.MarkDirty(true);
    return z == Z_OK && raw_len == Tile::BYTE_SIZE;
}

uint64_t HashBrushTip(const BrushTip& tip) noexcept {
    uint64_t h = kFnvOffsetBasis;
    MixU32(h, static_cast<uint32_t>(tip.Width()));
    MixU32(h, static_cast<uint32_t>(tip.Height()));
    for (uint8_t b : tip.Mask()) {
        h ^= b;
        h *= kFnvPrime;
    }
    return (h == 0) ? 1ULL : h;   // 0 reservado para "sem ponta customizada"
}

bool EncodeBrushTip(const BrushTip& tip, CustomTipDataMsg& out) {
    if (tip.Width() <= 0 || tip.Height() <= 0 ||
        tip.Width() > kDefaultMaxTipDimension || tip.Height() > kDefaultMaxTipDimension) {
        return false;
    }
    const std::vector<uint8_t>& mask = tip.Mask();
    if (mask.size() != static_cast<size_t>(tip.Width()) * static_cast<size_t>(tip.Height())) {
        return false;
    }
    uLongf len = compressBound(static_cast<uLong>(mask.size()));
    out.compressed_mask.resize(len);
    const int z = compress2(out.compressed_mask.data(), &len, mask.data(),
                            static_cast<uLong>(mask.size()), kTileZlibLevel);
    if (z != Z_OK || len > kMaxFramePayload) {
        out.compressed_mask.clear();
        return false;
    }
    out.compressed_mask.resize(len);
    out.tip_hash = HashBrushTip(tip);
    out.width = static_cast<uint16_t>(tip.Width());
    out.height = static_cast<uint16_t>(tip.Height());
    out.name = tip.Name().substr(0, kMaxResourceNameBytes);
    return true;
}

BrushTipPtr DecodeBrushTip(const CustomTipDataMsg& msg) {
    if (msg.tip_hash == 0 || msg.width == 0 || msg.height == 0 ||
        msg.width > kDefaultMaxTipDimension || msg.height > kDefaultMaxTipDimension ||
        msg.compressed_mask.empty()) {
        return nullptr;
    }
    const size_t expected = static_cast<size_t>(msg.width) * static_cast<size_t>(msg.height);
    std::vector<uint8_t> mask(expected);
    uLongf raw_len = static_cast<uLongf>(expected);
    const int z = uncompress(mask.data(), &raw_len, msg.compressed_mask.data(),
                             static_cast<uLong>(msg.compressed_mask.size()));
    if (z != Z_OK || raw_len != expected) {
        return nullptr;
    }
    BrushTipPtr tip = BrushTip::FromMask(msg.width, msg.height, std::move(mask), msg.name);
    if (!tip || HashBrushTip(*tip) != msg.tip_hash) {
        return nullptr;
    }
    return tip;
}

uint32_t ComputePlaneCrc32(const Layer& layer, int32_t plane) {
    const SparseGrid& grid = PlaneGrid(layer, plane);
    const auto& tiles = grid.Tiles();
    std::vector<std::pair<int32_t, int32_t>> coords;
    coords.reserve(tiles.size());
    for (const auto& [key, tile] : tiles) {
        if (tile && !tile->IsCompletelyTransparent()) {
            coords.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        }
    }
    std::sort(coords.begin(), coords.end());
    uLong crc = crc32(0L, Z_NULL, 0);
    for (const auto& [tx, ty] : coords) {
        const Tile* tile = grid.GetTile(tx, ty);
        if (!tile) {
            continue;
        }
        const int32_t pair[2] = {tx, ty};
        crc = crc32(crc, reinterpret_cast<const Bytef*>(pair), sizeof(pair));
        crc = crc32(crc, reinterpret_cast<const Bytef*>(tile->Data()),
                    static_cast<uInt>(Tile::PIXEL_COUNT * sizeof(Color32)));
    }
    if (IsMaskPlane(plane)) {
        const auto state = static_cast<Bytef>(MaskStateOf(layer));   // ligada ou não também tem de bater
        crc = crc32(crc, &state, sizeof(state));
    }
    return static_cast<uint32_t>(crc);
}

uint32_t ComputeLayerCrc32(const Layer& layer) {
    return ComputePlaneCrc32(layer, layer.Id());
}

} // namespace Draw::Coop
