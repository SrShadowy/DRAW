#include "psd_layer_writer.hpp"
#include "psd_format.hpp"
#include "psd_channel_decoder.hpp"
#include "psd_layer_parser.hpp"
#include "psd_layer_record_writer.hpp"
#include "psd_zip_channel.hpp"
#include "../core/layers/layer_tree.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace Draw {

namespace {

constexpr size_t kPackBitsMaxRun = 128;
constexpr size_t kPackBitsMinRun = 3;          // corrida mais curta que compensa (2 bytes por corrida)
constexpr size_t kPsdCompressionHeaderBytes = 2;
constexpr size_t kPsdMaxLayerCount = static_cast<size_t>(std::numeric_limits<int16_t>::max());
constexpr int64_t kLayerInfoAlign = 2;
constexpr int64_t kBlockAlign = 4;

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

// Um canal de camada, na compressão da profundidade do arquivo: PackBits em 8 bits, zip em 16.
class LayerChannel {
public:
    LayerChannel(PsdVariant variant, bool sixteen_bits) : variant_(variant) {
        if (sixteen_bits) {
            zip_ = std::make_unique<PsdZipChannel>();
        }
    }

    void AddRow(const std::vector<uint8_t>& row) {
        if (zip_) {
            zip_->AddRow(row.data(), row.size());
        } else {
            rle_.AddRow(row.data(), row.size());
        }
    }

    // Grava o canal e, em `length_at`, o tamanho dele. false = não cabe no formato ou o zlib falhou.
    bool Write(BigEndianWriter& out, std::streamoff length_at) {
        if (zip_ && !zip_->Finish()) {
            return false;
        }
        const std::vector<uint8_t>& data = zip_ ? zip_->Data() : rle_.data;
        const size_t table_bytes = PsdRowCountBytes(variant_) * rle_.row_sizes.size();   // vazia no zip
        if (!PatchPsdLength(out, variant_, length_at, kPsdCompressionHeaderBytes + table_bytes + data.size())) {
            return false;
        }
        out.U16(zip_ ? kPsdCompressionZipPredict : kPsdCompressionRle);
        rle_.WriteRowTable(out, variant_);
        out.Bytes(data.data(), data.size());
        return true;
    }

private:
    PsdVariant variant_;
    PsdRleChannel rle_;
    std::unique_ptr<PsdZipChannel> zip_;
};

// A Cor da Camada do DRAW usa duas cores e não tem par no PSD: vai aplicada.
void BakeLayerColor(const Layer& layer, std::vector<Color32>& pixels) {
    if (!layer.HasLayerColor()) {
        return;
    }
    for (Color32& pixel : pixels) {
        pixel = ApplyLayerColor(pixel, layer.LayerColor(), layer.SubColor());
    }
}

// Os canais -1 (alfa), 0, 1, 2 da camada dentro de `rect`, nesta ordem.
bool WriteLayerPixels(BigEndianWriter& out, const PsdLayerEntry& entry, PsdVariant variant, bool sixteen_bits) {
    std::vector<LayerChannel> channels;
    for (size_t c = 0; c < kPsdPixelChannels; ++c) {
        channels.emplace_back(variant, sixteen_bits);
    }
    const RectI& rect = entry.rect;
    const auto width = static_cast<size_t>(rect.Width());
    std::vector<Color32> pixels(width);
    std::array<std::vector<uint8_t>, kPsdPixelChannels> rows;
    for (auto& row : rows) {
        row.resize(width);
    }
    for (int32_t y = rect.y0; y < rect.y1; ++y) {
        ReadGridRow(entry.layer->Grid(), y, rect.x0, rect.x1, pixels.data());
        BakeLayerColor(*entry.layer, pixels);
        for (size_t i = 0; i < width; ++i) {
            rows[0][i] = pixels[i].a;
            rows[1][i] = pixels[i].r;
            rows[2][i] = pixels[i].g;
            rows[3][i] = pixels[i].b;
        }
        for (size_t c = 0; c < kPsdPixelChannels; ++c) {
            channels[c].AddRow(rows[c]);
        }
    }
    for (size_t c = 0; c < kPsdPixelChannels; ++c) {
        if (!channels[c].Write(out, entry.length_at[c])) {
            return false;
        }
    }
    return true;
}

// Máscara do PSD: 255 = à mostra. A do DRAW guarda o quanto esconde (alfa), então inverte.
bool WriteLayerMask(BigEndianWriter& out, const PsdLayerEntry& entry, std::streamoff length_at, PsdVariant variant,
                    bool sixteen_bits) {
    LayerChannel channel(variant, sixteen_bits);
    const RectI& rect = entry.mask_rect;
    const auto width = static_cast<size_t>(rect.Width());
    std::vector<Color32> pixels(width);
    std::vector<uint8_t> row(width);
    for (int32_t y = rect.y0; y < rect.y1; ++y) {
        ReadGridRow(entry.layer->MaskGrid(), y, rect.x0, rect.x1, pixels.data());
        for (size_t i = 0; i < width; ++i) {
            row[i] = static_cast<uint8_t>(kPsdMaxAlpha - pixels[i].a);
        }
        channel.AddRow(row);
    }
    return channel.Write(out, length_at);
}

// Canal sem pixels: só o cabeçalho de compressão (cru, nenhum byte).
bool WriteEmptyChannel(BigEndianWriter& out, std::streamoff length_at, PsdVariant variant) {
    const bool fits = PatchPsdLength(out, variant, length_at, kPsdCompressionHeaderBytes);
    out.U16(kPsdCompressionRaw);
    return fits;
}

bool WriteEntryChannels(BigEndianWriter& out, const PsdLayerEntry& entry, PsdVariant variant, bool sixteen_bits) {
    if (entry.kind != PsdEntryKind::Pixels || entry.rect.IsEmpty()) {
        for (size_t c = 0; c < kPsdPixelChannels; ++c) {
            WriteEmptyChannel(out, entry.length_at[c], variant);
        }
    } else if (!WriteLayerPixels(out, entry, variant, sixteen_bits)) {
        return false;
    }
    if (entry.length_at.size() == kPsdPixelChannels) {
        return true;
    }
    const std::streamoff mask_at = entry.length_at[kPsdPixelChannels];
    return entry.mask_rect.IsEmpty() ? WriteEmptyChannel(out, mask_at, variant)
                                     : WriteLayerMask(out, entry, mask_at, variant, sixteen_bits);
}

// Completa com zeros até `align` bytes, contados do fim do campo de tamanho, e grava o tamanho nele.
bool CloseLength(BigEndianWriter& out, PsdVariant variant, std::streamoff length_at, int64_t align) {
    const auto body_at = length_at + static_cast<std::streamoff>(PsdLengthBytes(variant));
    while ((out.Tell() - body_at) % align != 0) {
        out.U8(0);
    }
    return PatchPsdLength(out, variant, length_at, static_cast<uint64_t>(out.Tell() - body_at));
}

// A contagem, os registros e os dados dos canais.
bool WriteLayerInfo(BigEndianWriter& out, std::vector<PsdLayerEntry>& entries, PsdVariant variant, bool sixteen_bits) {
    // Negativo: o primeiro canal alfa da imagem achatada é a transparência dela.
    out.I16(static_cast<int16_t>(-static_cast<int>(entries.size())));
    for (auto& entry : entries) {
        WritePsdLayerRecord(out, entry, variant);
    }
    for (const auto& entry : entries) {
        if (!WriteEntryChannels(out, entry, variant, sixteen_bits)) {
            return false;
        }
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
    row_sizes.push_back(static_cast<uint32_t>(data.size() - before));
}

void PsdRleChannel::AddRowAtDepth(const std::vector<uint8_t>& row, bool sixteen_bits, std::vector<uint8_t>& wide) {
    if (!sixteen_bits) {
        AddRow(row.data(), row.size());
        return;
    }
    wide.resize(row.size() * 2);
    for (size_t i = 0; i < row.size(); ++i) {
        wide[i * 2] = row[i];
        wide[i * 2 + 1] = row[i];
    }
    AddRow(wide.data(), wide.size());
}

void PsdRleChannel::WriteRowTable(BigEndianWriter& out, PsdVariant variant) const {
    for (const uint32_t size : row_sizes) {
        if (variant == PsdVariant::Psb) {
            out.U32(size);
        } else {
            out.U16(static_cast<uint16_t>(size));   // 30000 px em 16 bits cabem
        }
    }
}

bool WritePsdLayerSection(BigEndianWriter& out, const Canvas& canvas, PsdVariant variant, bool sixteen_bits) {
    std::vector<PsdLayerEntry> entries = CollectEntries(canvas);
    if (entries.size() > kPsdMaxLayerCount) {
        return false;
    }
    for (auto& entry : entries) {
        if (entry.kind == PsdEntryKind::Pixels) {
            entry.rect = ClipToCanvas(entry.layer->Grid().ContentBounds(), canvas.Width(), canvas.Height());
        }
        if (entry.HasMask()) {
            entry.mask_rect = ClipToCanvas(entry.layer->MaskGrid().ContentBounds(), canvas.Width(), canvas.Height());
        }
    }

    const std::streamoff section_at = out.Tell();
    WritePsdLength(out, variant, 0);
    const std::streamoff info_at = out.Tell();
    WritePsdLength(out, variant, 0);   // em 16 bits fica zero: as camadas vão no "Lr16"
    if (!entries.empty() && !sixteen_bits) {
        if (!WriteLayerInfo(out, entries, variant, sixteen_bits) ||
            !CloseLength(out, variant, info_at, kLayerInfoAlign)) {
            return false;
        }
    }
    out.U32(0);   // informação global de máscara: nenhuma
    if (!entries.empty() && sixteen_bits) {
        out.Tag("8BIM");
        out.Tag("Lr16");
        const std::streamoff block_at = out.Tell();
        WritePsdLength(out, variant, 0);
        if (!WriteLayerInfo(out, entries, variant, sixteen_bits) ||
            !CloseLength(out, variant, block_at, kBlockAlign)) {
            return false;
        }
    }
    if (!CloseLength(out, variant, section_at, 1)) {
        return false;
    }
    return out.Good();
}

} // namespace Draw
