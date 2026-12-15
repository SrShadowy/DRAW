#include "psd_layer_writer.hpp"
#include "psd_format.hpp"
#include "psd_channel_decoder.hpp"
#include "psd_layer_parser.hpp"
#include "psd_layer_record_writer.hpp"
#include "../core/layers/layer_tree.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace Draw {

namespace {

constexpr size_t kPackBitsMaxRun = 128;
constexpr size_t kPackBitsMinRun = 3;          // corrida mais curta que compensa (2 bytes por corrida)
constexpr size_t kPsdCompressionHeaderBytes = 2;
constexpr size_t kPsdRowSizeBytes = 2;
constexpr uint64_t kPsdMaxLength = std::numeric_limits<uint32_t>::max();
constexpr size_t kPsdMaxLayerCount = static_cast<size_t>(std::numeric_limits<int16_t>::max());
constexpr int64_t kLayerInfoAlign = 2;

PsdLayerEntry MakeEntry(const Layer* layer, PsdEntryKind kind) {
    PsdLayerEntry entry;
    entry.layer = layer;
    entry.kind = kind;
    return entry;
}

// Camadas de baixo para cima, como o PSD as quer: pasta = marcador de fim, filhas, registro da
// pasta. A ordem entre irmãs é a do canvas (a pasta conta pela própria posição).
void AppendChildren(int parent_id,
                    const std::unordered_map<int, std::vector<const Layer*>>& children,
                    std::unordered_set<int>& opened,
                    int depth,
                    std::vector<PsdLayerEntry>& out) {
    const auto it = children.find(parent_id);
    if (it == children.end()) return;
    for (const Layer* layer : it->second) {
        if (layer->Type() != LayerType::Folder) {
            out.push_back(MakeEntry(layer, PsdEntryKind::Pixels));
            continue;
        }
        // Ciclo entre pastas ou profundidade absurda (arquivo malformado): a pasta fica de fora.
        if (depth >= kMaxFolderDepth || !opened.insert(layer->Id()).second) {
            continue;
        }
        out.push_back(MakeEntry(layer, PsdEntryKind::FolderEnd));
        AppendChildren(layer->Id(), children, opened, depth + 1, out);
        out.push_back(MakeEntry(layer, PsdEntryKind::Folder));
    }
}

std::vector<PsdLayerEntry> CollectEntries(const Canvas& canvas) {
    std::unordered_map<int, std::vector<const Layer*>> children;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer) continue;
        int parent_id = layer->ParentFolderId();
        const Layer* parent = (parent_id != 0) ? canvas.FindLayerById(parent_id) : nullptr;
        if (!parent || parent == layer || parent->Type() != LayerType::Folder) {
            parent_id = 0;   // pasta que não existe: a camada fica na raiz
        }
        children[parent_id].push_back(layer);
    }
    std::vector<PsdLayerEntry> entries;
    std::unordered_set<int> opened;
    AppendChildren(0, children, opened, 0, entries);
    return entries;
}

RectI ClipToCanvas(const RectI& rect, int32_t width, int32_t height) {
    const RectI clipped(std::max(rect.x0, 0), std::max(rect.y0, 0),
                        std::min(rect.x1, width), std::min(rect.y1, height));
    return clipped.IsEmpty() ? RectI() : clipped;
}

// Uma linha [x0, x1) da grade, ladrilho a ladrilho (sem ladrilho = transparente).
void ReadGridRow(const SparseGrid& grid, int32_t y, int32_t x0, int32_t x1, Color32* out) {
    const int32_t ty = y >> Tile::COORD_SHIFT;
    const int32_t local_y = y & Tile::COORD_MASK;
    int32_t x = x0;
    while (x < x1) {
        const int32_t tx = x >> Tile::COORD_SHIFT;
        const int32_t segment_end = std::min(x1, (tx + 1) * Tile::SIZE);
        const auto count = static_cast<size_t>(segment_end - x);
        Color32* dst = out + (x - x0);
        if (const Tile* tile = grid.GetTile(tx, ty)) {
            const size_t offset = static_cast<size_t>(local_y) * Tile::SIZE + static_cast<size_t>(x & Tile::COORD_MASK);
            std::copy_n(tile->Data() + offset, count, dst);
        } else {
            std::fill_n(dst, count, Color32::Transparent());
        }
        x = segment_end;
    }
}

// Os canais -1 (alfa), 0, 1, 2 da camada dentro de `rect`, nesta ordem.
std::array<PsdRleChannel, kPsdPixelChannels> CompressLayerPixels(const SparseGrid& grid, const RectI& rect) {
    std::array<PsdRleChannel, kPsdPixelChannels> channels;
    const auto width = static_cast<size_t>(rect.Width());
    std::vector<Color32> pixels(width);
    std::array<std::vector<uint8_t>, kPsdPixelChannels> rows;
    for (auto& row : rows) {
        row.resize(width);
    }
    for (int32_t y = rect.y0; y < rect.y1; ++y) {
        ReadGridRow(grid, y, rect.x0, rect.x1, pixels.data());
        for (size_t i = 0; i < width; ++i) {
            rows[0][i] = pixels[i].a;
            rows[1][i] = pixels[i].r;
            rows[2][i] = pixels[i].g;
            rows[3][i] = pixels[i].b;
        }
        for (size_t c = 0; c < kPsdPixelChannels; ++c) {
            channels[c].AddRow(rows[c].data(), width);
        }
    }
    return channels;
}

// Máscara do PSD: 255 = à mostra. A do DRAW guarda o quanto esconde (alfa), então inverte.
PsdRleChannel CompressLayerMask(const SparseGrid& mask, const RectI& rect) {
    PsdRleChannel channel;
    const auto width = static_cast<size_t>(rect.Width());
    std::vector<Color32> pixels(width);
    std::vector<uint8_t> row(width);
    for (int32_t y = rect.y0; y < rect.y1; ++y) {
        ReadGridRow(mask, y, rect.x0, rect.x1, pixels.data());
        for (size_t i = 0; i < width; ++i) {
            row[i] = static_cast<uint8_t>(kPsdMaxAlpha - pixels[i].a);
        }
        channel.AddRow(row.data(), width);
    }
    return channel;
}

// Canal sem pixels: só o cabeçalho de compressão (cru, nenhum byte).
bool WriteEmptyChannel(BigEndianWriter& out, std::streamoff length_at) {
    out.PatchU32(length_at, static_cast<uint32_t>(kPsdCompressionHeaderBytes));
    out.U16(kPsdCompressionRaw);
    return true;
}

bool WriteChannel(BigEndianWriter& out, std::streamoff length_at, const PsdRleChannel& channel) {
    const uint64_t bytes = channel.LayerChannelBytes();
    if (bytes > kPsdMaxLength) {
        return false;
    }
    out.PatchU32(length_at, static_cast<uint32_t>(bytes));
    channel.WriteAsLayerChannel(out);
    return true;
}

bool WriteEntryChannels(BigEndianWriter& out, const PsdLayerEntry& entry) {
    size_t next = 0;
    if (entry.kind != PsdEntryKind::Pixels || entry.rect.IsEmpty()) {
        for (size_t c = 0; c < kPsdPixelChannels; ++c) {
            WriteEmptyChannel(out, entry.length_at[next++]);
        }
    } else {
        const auto channels = CompressLayerPixels(entry.layer->Grid(), entry.rect);
        for (const auto& channel : channels) {
            if (!WriteChannel(out, entry.length_at[next++], channel)) return false;
        }
    }
    if (next < entry.length_at.size()) {
        if (entry.mask_rect.IsEmpty()) {
            return WriteEmptyChannel(out, entry.length_at[next]);
        }
        return WriteChannel(out, entry.length_at[next], CompressLayerMask(entry.layer->MaskGrid(), entry.mask_rect));
    }
    return true;
}

} // namespace

void PackBitsEncodeRow(const uint8_t* row, size_t count, std::vector<uint8_t>& out) {
    size_t i = 0;
    while (i < count) {
        size_t run = 1;
        while (i + run < count && run < kPackBitsMaxRun && row[i + run] == row[i]) {
            ++run;
        }
        if (run >= kPackBitsMinRun) {
            out.push_back(static_cast<uint8_t>(static_cast<int8_t>(1 - static_cast<int>(run))));
            out.push_back(row[i]);
            i += run;
            continue;
        }
        const size_t literal_start = i;
        while (i < count && i - literal_start < kPackBitsMaxRun) {
            const bool run_starts = i + kPackBitsMinRun - 1 < count
                && row[i] == row[i + 1] && row[i] == row[i + 2];
            if (run_starts) break;
            ++i;
        }
        out.push_back(static_cast<uint8_t>(i - literal_start - 1));
        out.insert(out.end(), row + literal_start, row + i);
    }
}

void PsdRleChannel::AddRow(const uint8_t* row, size_t count) {
    const size_t before = data.size();
    PackBitsEncodeRow(row, count, data);
    row_sizes.push_back(static_cast<uint16_t>(data.size() - before));
}

uint64_t PsdRleChannel::LayerChannelBytes() const noexcept {
    return kPsdCompressionHeaderBytes + kPsdRowSizeBytes * row_sizes.size() + data.size();
}

void PsdRleChannel::WriteAsLayerChannel(BigEndianWriter& out) const {
    out.U16(kPsdCompressionRle);
    for (const uint16_t size : row_sizes) {
        out.U16(size);
    }
    out.Bytes(data.data(), data.size());
}

bool WritePsdLayerSection(BigEndianWriter& out, const Canvas& canvas) {
    std::vector<PsdLayerEntry> entries = CollectEntries(canvas);
    if (entries.size() > kPsdMaxLayerCount) {
        return false;
    }
    for (auto& entry : entries) {
        if (entry.kind != PsdEntryKind::Pixels) continue;
        entry.rect = ClipToCanvas(entry.layer->Grid().ContentBounds(), canvas.Width(), canvas.Height());
        if (entry.layer->HasMask()) {
            entry.mask_rect = ClipToCanvas(entry.layer->MaskGrid().ContentBounds(), canvas.Width(), canvas.Height());
        }
    }

    const std::streamoff section_at = out.Tell();
    out.U32(0);
    const std::streamoff info_at = out.Tell();
    out.U32(0);
    if (!entries.empty()) {
        // Negativo: o primeiro canal alfa da imagem achatada é a transparência dela.
        out.I16(static_cast<int16_t>(-static_cast<int>(entries.size())));
        for (auto& entry : entries) {
            WritePsdLayerRecord(out, entry);
        }
        for (const auto& entry : entries) {
            if (!WriteEntryChannels(out, entry)) return false;
        }
        if ((out.Tell() - info_at - kPsdLengthFieldBytes) % kLayerInfoAlign != 0) {
            out.U8(0);
        }
        const auto info_len = static_cast<uint64_t>(out.Tell() - info_at - kPsdLengthFieldBytes);
        if (info_len > kPsdMaxLength) return false;
        out.PatchU32(info_at, static_cast<uint32_t>(info_len));
    }
    out.U32(0);   // informação global de máscara: nenhuma

    const auto section_len = static_cast<uint64_t>(out.Tell() - section_at - kPsdLengthFieldBytes);
    if (section_len > kPsdMaxLength) return false;
    out.PatchU32(section_at, static_cast<uint32_t>(section_len));
    return out.Good();
}

} // namespace Draw
