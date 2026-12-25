#include "psd_channel_decoder.hpp"
#include "psd_format.hpp"
#include "sample16.hpp"
#include <algorithm>
#include <cstring>
#include <zlib.h>

namespace Draw {

namespace {

constexpr size_t kBitsPerByte = 8;
constexpr size_t kBytesPerSample16 = 2;
constexpr uint8_t kPackBitsNop = 128;
constexpr int kPackBitsRepeatBase = 257;
// Maior lado de um PSD (versão 1) pela especificação; o maior canal é esse quadrado em 16 bits.
constexpr size_t kMaxChannelBufferBytes = kPsdMaxDimensionPx * kPsdMaxDimensionPx * kBytesPerSample16;
// Quanto cada byte guardado pode render ao descomprimir: o deflate chega a ~1032:1; no PackBits,
// 2 bytes (cabeçalho + valor) viram no máximo 128. Um canal que pede mais que isso do que há no
// arquivo é forjado: recusar antes de alocar (o arquivo é entrada não confiável).
constexpr size_t kZlibMaxRatio = 1032;
constexpr size_t kPackBitsMaxRatio = 64;

bool InflateZlibBuffer(const uint8_t* src, size_t src_len, std::vector<uint8_t>& out, size_t expected_bytes) {
    if (expected_bytes == 0) {
        out.clear();
        return true;
    }
    if (expected_bytes > kMaxChannelBufferBytes || expected_bytes > src_len * kZlibMaxRatio) {
        return false;
    }
    out.resize(expected_bytes);

    z_stream zs{};
    zs.next_in = const_cast<Bytef*>(src);
    zs.avail_in = static_cast<uInt>(src_len);
    zs.next_out = out.data();
    zs.avail_out = static_cast<uInt>(expected_bytes);

    if (inflateInit(&zs) != Z_OK) {
        return false;
    }
    const int ret = inflate(&zs, Z_FINISH);
    const size_t total_out = zs.total_out;
    inflateEnd(&zs);

    return (ret == Z_STREAM_END || ret == Z_OK) && total_out == expected_bytes;
}

void UndoHorizontalPrediction(std::vector<uint8_t>& raw, int32_t width, int32_t height, uint16_t depth) noexcept {
    if (width <= 1 || height <= 0) {
        return;
    }
    if (depth == kPsdDepth8) {
        const size_t row_bytes = static_cast<size_t>(width);
        for (int32_t y = 0; y < height; ++y) {
            uint8_t* row = raw.data() + static_cast<size_t>(y) * row_bytes;
            for (int32_t x = 1; x < width; ++x) {
                row[x] = static_cast<uint8_t>(row[x] + row[x - 1]);
            }
        }
        return;
    }
    if (depth == kPsdDepth16) {
        const size_t row_bytes = static_cast<size_t>(width) * kBytesPerSample16;
        for (int32_t y = 0; y < height; ++y) {
            uint8_t* row = raw.data() + static_cast<size_t>(y) * row_bytes;
            uint16_t prev = static_cast<uint16_t>((uint16_t{row[0]} << 8) | row[1]);
            for (int32_t x = 1; x < width; ++x) {
                const size_t idx = static_cast<size_t>(x) * kBytesPerSample16;
                const uint16_t delta = static_cast<uint16_t>((uint16_t{row[idx]} << 8) | row[idx + 1]);
                const uint16_t val = static_cast<uint16_t>(prev + delta);
                row[idx] = static_cast<uint8_t>(val >> 8);
                row[idx + 1] = static_cast<uint8_t>(val & 0xFFu);
                prev = val;
            }
        }
    }
}

bool ConvertRawTo8Bit(const uint8_t* raw,
                      int32_t width,
                      int32_t height,
                      uint16_t depth,
                      std::vector<uint8_t>& out_8bit) {
    const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (depth == kPsdDepth8) {
        out_8bit.assign(raw, raw + pixel_count);
        return true;
    }
    if (depth == kPsdDepth16) {
        out_8bit.resize(pixel_count);
        for (size_t i = 0; i < pixel_count; ++i) {
            const uint8_t* be = raw + i * kBytesPerSample16;
            out_8bit[i] = Sample16To8(static_cast<uint16_t>((be[0] << 8) | be[1]));
        }
        return true;
    }
    if (depth == kPsdDepth1) {
        out_8bit.resize(pixel_count);
        const size_t row_bytes = (static_cast<size_t>(width) + 7u) / kBitsPerByte;
        for (int32_t y = 0; y < height; ++y) {
            const uint8_t* row = raw + static_cast<size_t>(y) * row_bytes;
            for (int32_t x = 0; x < width; ++x) {
                const uint8_t byte_val = row[static_cast<size_t>(x) / kBitsPerByte];
                const int bit_shift = 7 - (x % 8);
                const bool bit_set = ((byte_val >> bit_shift) & 1u) != 0;
                out_8bit[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)] =
                    bit_set ? 0u : 255u;
            }
        }
        return true;
    }
    return false;
}

size_t RowByteCount(int32_t width, uint16_t depth) noexcept {
    if (depth == kPsdDepth16) {
        return static_cast<size_t>(width) * kBytesPerSample16;
    }
    if (depth == kPsdDepth1) {
        return (static_cast<size_t>(width) + 7u) / kBitsPerByte;
    }
    return static_cast<size_t>(width);
}

// A tabela com o tamanho de cada linha comprimida vem inteira antes dos dados: se o que resta do
// arquivo não a contém, a contagem de linhas é forjada (conferir antes de alocar).
[[nodiscard]] bool RowTableFits(const BigEndianCursor& cursor, size_t rows) noexcept {
    return rows <= cursor.Remaining() / sizeof(uint16_t);
}

bool DecodeRleRows(BigEndianCursor& cursor,
                   const std::vector<uint16_t>& row_counts,
                   size_t row_bytes,
                   std::vector<uint8_t>& out_raw) {
    size_t comp_total = 0;
    for (const uint16_t count : row_counts) {
        comp_total += count;
    }
    const size_t raw_total = row_counts.size() * row_bytes;
    if (comp_total > cursor.Remaining() || raw_total > comp_total * kPackBitsMaxRatio) {
        return false;
    }
    out_raw.assign(raw_total, 0);
    for (size_t r = 0; r < row_counts.size(); ++r) {
        const size_t comp_len = row_counts[r];
        if (comp_len > cursor.Remaining()) {
            return false;
        }
        BigEndianCursor row_cur = cursor.Window(comp_len);
        if (!cursor.Skip(comp_len)) {
            return false;
        }
        if (!DecodePackBitsRow(row_cur, out_raw.data() + r * row_bytes, row_bytes)) {
            return false;
        }
    }
    return true;
}

} // namespace

bool DecodePackBitsRow(BigEndianCursor& cursor, uint8_t* out_row, size_t expected_bytes) noexcept {
    size_t out_pos = 0;
    while (out_pos < expected_bytes && cursor.Remaining() > 0) {
        uint8_t header = 0;
        if (!cursor.U8(header)) {
            return false;
        }
        if (header == kPackBitsNop) {
            continue;
        }
        if (header < kPackBitsNop) {
            const size_t count = static_cast<size_t>(header) + 1u;
            if (out_pos + count > expected_bytes || cursor.Remaining() < count) {
                return false;
            }
            if (!cursor.Bytes(out_row + out_pos, count)) {
                return false;
            }
            out_pos += count;
        } else {
            const size_t count = static_cast<size_t>(kPackBitsRepeatBase - static_cast<int>(header));
            uint8_t val = 0;
            if (out_pos + count > expected_bytes || !cursor.U8(val)) {
                return false;
            }
            std::memset(out_row + out_pos, val, count);
            out_pos += count;
        }
    }
    return out_pos == expected_bytes;
}

bool DecodePsdLayerChannel(BigEndianCursor& cursor,
                           int32_t width,
                           int32_t height,
                           uint16_t depth,
                           std::vector<uint8_t>& out_8bit) {
    out_8bit.clear();
    if (width <= 0 || height <= 0) {
        return true;
    }

    uint16_t compression = 0;
    if (!cursor.U16(compression)) {
        return false;
    }

    const size_t row_bytes = RowByteCount(width, depth);
    const size_t total_raw_bytes = row_bytes * static_cast<size_t>(height);
    if (total_raw_bytes > kMaxChannelBufferBytes) {
        return false;
    }

    std::vector<uint8_t> raw;
    if (compression == kPsdCompressionRaw) {
        if (total_raw_bytes > cursor.Remaining()) {
            return false;
        }
        raw.resize(total_raw_bytes);
        if (!cursor.Bytes(raw.data(), total_raw_bytes)) {
            return false;
        }
    } else if (compression == kPsdCompressionRle) {
        if (!RowTableFits(cursor, static_cast<size_t>(height))) {
            return false;
        }
        std::vector<uint16_t> row_counts(static_cast<size_t>(height));
        for (int32_t y = 0; y < height; ++y) {
            if (!cursor.U16(row_counts[static_cast<size_t>(y)])) {
                return false;
            }
        }
        if (!DecodeRleRows(cursor, row_counts, row_bytes, raw)) {
            return false;
        }
    } else if (compression == kPsdCompressionZip || compression == kPsdCompressionZipPredict) {
        // Descomprime direto do arquivo (mapeado), sem copiar os bytes comprimidos antes.
        const size_t comp_bytes = cursor.Remaining();
        const uint8_t* comp = cursor.Position();
        cursor.Skip(comp_bytes);
        if (!InflateZlibBuffer(comp, comp_bytes, raw, total_raw_bytes)) {
            return false;
        }
        if (compression == kPsdCompressionZipPredict) {
            UndoHorizontalPrediction(raw, width, height, depth);
        }
    } else {
        return false;
    }

    return ConvertRawTo8Bit(raw.data(), width, height, depth, out_8bit);
}

bool DecodePsdMergedChannels(BigEndianCursor& cursor,
                             int32_t width,
                             int32_t height,
                             uint16_t channels,
                             uint16_t depth,
                             std::vector<std::vector<uint8_t>>& out_channels) {
    out_channels.clear();
    if (width <= 0 || height <= 0 || channels == 0) {
        return false;
    }

    uint16_t compression = 0;
    if (!cursor.U16(compression)) {
        return false;
    }

    const size_t row_bytes = RowByteCount(width, depth);
    const size_t plane_bytes = row_bytes * static_cast<size_t>(height);
    if (plane_bytes > kMaxChannelBufferBytes) {
        return false;
    }

    // Os extras (seleções salvas, cor especial) ficam no arquivo: descomprimi-los só gastaria memória.
    const uint16_t used = std::min(channels, kPsdMergedChannelsUsed);
    out_channels.resize(used);
    if (compression == kPsdCompressionRaw) {
        if (plane_bytes * channels > cursor.Remaining()) {
            return false;
        }
        std::vector<uint8_t> raw(plane_bytes);
        for (uint16_t c = 0; c < used; ++c) {
            if (!cursor.Bytes(raw.data(), plane_bytes)) {
                return false;
            }
            if (!ConvertRawTo8Bit(raw.data(), width, height, depth, out_channels[c])) {
                return false;
            }
        }
        return true;
    }

    if (compression == kPsdCompressionRle) {
        const size_t total_rows = static_cast<size_t>(channels) * static_cast<size_t>(height);
        if (!RowTableFits(cursor, total_rows)) {
            return false;
        }
        std::vector<uint16_t> all_row_counts(total_rows);
        for (size_t i = 0; i < total_rows; ++i) {
            if (!cursor.U16(all_row_counts[i])) {
                return false;
            }
        }
        std::vector<uint8_t> raw;
        for (uint16_t c = 0; c < used; ++c) {
            const size_t offset = static_cast<size_t>(c) * static_cast<size_t>(height);
            std::vector<uint16_t> plane_counts(
                all_row_counts.begin() + static_cast<std::ptrdiff_t>(offset),
                all_row_counts.begin() + static_cast<std::ptrdiff_t>(offset + static_cast<size_t>(height)));
            if (!DecodeRleRows(cursor, plane_counts, row_bytes, raw)) {
                return false;
            }
            if (!ConvertRawTo8Bit(raw.data(), width, height, depth, out_channels[c])) {
                return false;
            }
        }
        return true;
    }

    return false;
}

} // namespace Draw
