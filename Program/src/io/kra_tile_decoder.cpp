#include "kra_tile_decoder.hpp"
#include "grid_row_writer.hpp"
#include "icc_linear.hpp"
#include "sample16.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>

namespace Draw {

namespace {

constexpr size_t kMaxKraTileBytes = 16u * 1024u * 1024u;
// Entrada não confiável: lados e posições absurdos estourariam as contas de tamanho e de índice.
constexpr int32_t kMaxKraTileSide = 4096;
constexpr int32_t kMaxKraCoordPx = 1 << 24;
constexpr int32_t kKraDataVersion = 2;
constexpr uint8_t kTileRaw = 0;
constexpr uint8_t kTileCompressed = 1;
constexpr uint8_t kLzfLiteralLimit = 32;
constexpr uint8_t kLzfLongMatchFlag = 7;
constexpr uint8_t kMaxAlpha = 255;
constexpr int k8To16 = 257;

bool IsSaneCoord(int32_t v) noexcept {
    return v >= -kMaxKraCoordPx && v <= kMaxKraCoordPx;
}

// Bytes por pixel que o Krita grava em cada espaço de cor.
int32_t PixelBytes(KraColorSpace cs) noexcept {
    switch (cs) {
        case KraColorSpace::Rgba8: return 4;
        case KraColorSpace::Rgba16: return 8;
        case KraColorSpace::GrayA8: return 2;
        case KraColorSpace::GrayA16: return 4;
        case KraColorSpace::Alpha8: return 1;
        case KraColorSpace::Unsupported: break;
    }
    return 0;
}

uint16_t ReadU16(const uint8_t* le) noexcept {
    return static_cast<uint16_t>(le[0] | (le[1] << 8));
}

bool ReadLine(const uint8_t* data, size_t size, size_t& pos, std::string_view& out_line) noexcept {
    if (pos >= size) {
        return false;
    }
    const size_t start = pos;
    while (pos < size && data[pos] != '\n') {
        ++pos;
    }
    size_t end = pos;
    if (end > start && data[end - 1] == '\r') {
        --end;
    }
    if (pos < size && data[pos] == '\n') {
        ++pos;
    }
    out_line = std::string_view(reinterpret_cast<const char*>(data + start), end - start);
    return true;
}

bool ParseInt(std::string_view sv, int32_t& out) noexcept {
    if (sv.empty()) {
        return false;
    }
    const char* begin = sv.data();
    const char* end = sv.data() + sv.size();
    auto res = std::from_chars(begin, end, out);
    return res.ec == std::errc{} && res.ptr == end;
}

void DelinearizeBytes(const uint8_t* planar,
                      uint8_t* interleaved,
                      size_t pixel_count,
                      size_t pixel_size) noexcept {
    for (size_t p = 0; p < pixel_count; ++p) {
        for (size_t c = 0; c < pixel_size; ++c) {
            interleaved[p * pixel_size + c] = planar[c * pixel_count + p];
        }
    }
}

Color32 DecodeKraColor(const uint8_t* px, KraColorSpace cs, bool linear) noexcept {
    const auto color8 = [linear](uint8_t v) {
        return linear ? LinearToSrgb8(static_cast<uint16_t>(v * k8To16)) : v;
    };
    const auto color16 = [linear](const uint8_t* le) {
        return linear ? LinearToSrgb8(ReadU16(le)) : Sample16To8(ReadU16(le));
    };
    switch (cs) {
        case KraColorSpace::Rgba8:
            return Color32(color8(px[2]), color8(px[1]), color8(px[0]), px[3]);
        case KraColorSpace::Rgba16:
            return Color32(color16(px + 4), color16(px + 2), color16(px), Sample16To8(ReadU16(px + 6)));
        case KraColorSpace::GrayA8: {
            const uint8_t v = color8(px[0]);
            return Color32(v, v, v, px[1]);
        }
        case KraColorSpace::GrayA16: {
            const uint8_t v = color16(px);
            return Color32(v, v, v, Sample16To8(ReadU16(px + 2)));
        }
        case KraColorSpace::Alpha8:
        case KraColorSpace::Unsupported:
            break;
    }
    return Color32::Transparent();
}

Color32 DecodeKraPixel(const uint8_t* px, const KraPlane& plane) noexcept {
    if (plane.is_mask) {
        return Color32(0, 0, 0, static_cast<uint8_t>(kMaxAlpha - px[0]));
    }
    const Color32 color = DecodeKraColor(px, plane.color_space, plane.linear_light);
    return color.a > 0 ? color : Color32::Transparent();
}

bool ParseTileHeaderLine(std::string_view line,
                         int32_t& tx,
                         int32_t& ty,
                         std::string_view& comp_name,
                         int32_t& comp_size) noexcept {
    const size_t c1 = line.find(',');
    if (c1 == std::string_view::npos) return false;
    const size_t c2 = line.find(',', c1 + 1);
    if (c2 == std::string_view::npos) return false;
    const size_t c3 = line.find(',', c2 + 1);
    if (c3 == std::string_view::npos) return false;

    if (!ParseInt(line.substr(0, c1), tx)) return false;
    if (!ParseInt(line.substr(c1 + 1, c2 - c1 - 1), ty)) return false;
    comp_name = line.substr(c2 + 1, c3 - c2 - 1);
    if (!ParseInt(line.substr(c3 + 1), comp_size)) return false;
    return comp_size >= 0;
}

struct KraDataHeader {
    int32_t tile_w = 0;
    int32_t tile_h = 0;
    int32_t pixel_size = 0;
    int32_t tile_count = 0;
};

bool ReadDataHeader(const std::vector<uint8_t>& file_bytes, size_t& pos, KraDataHeader& header) noexcept {
    std::string_view line;
    int32_t version = 0;
    bool has_data = false;
    while (!has_data && ReadLine(file_bytes.data(), file_bytes.size(), pos, line)) {
        if (line.rfind("VERSION ", 0) == 0) {
            ParseInt(line.substr(8), version);
        } else if (line.rfind("TILEWIDTH ", 0) == 0) {
            ParseInt(line.substr(10), header.tile_w);
        } else if (line.rfind("TILEHEIGHT ", 0) == 0) {
            ParseInt(line.substr(11), header.tile_h);
        } else if (line.rfind("PIXELSIZE ", 0) == 0) {
            ParseInt(line.substr(10), header.pixel_size);
        } else if (line.rfind("DATA ", 0) == 0) {
            has_data = ParseInt(line.substr(5), header.tile_count);
        }
    }
    return has_data && version == kKraDataVersion && header.tile_count >= 0 && header.pixel_size > 0
        && header.tile_w > 0 && header.tile_w <= kMaxKraTileSide
        && header.tile_h > 0 && header.tile_h <= kMaxKraTileSide;
}

// O bloco de um ladrilho: um byte diz se o resto está comprimido. Comprimido, os canais vêm
// separados (todos os azuis, todos os verdes...); cru, os pixels vêm inteiros.
bool UnpackTile(const uint8_t* payload, size_t size, size_t pixel_count, size_t pixel_size,
                std::vector<uint8_t>& planar, std::vector<uint8_t>& interleaved) {
    if (size == 0) {
        return false;
    }
    const uint8_t flag = payload[0];
    if (flag == kTileRaw) {
        if (size - 1 != interleaved.size()) {
            return false;
        }
        std::memcpy(interleaved.data(), payload + 1, interleaved.size());
        return true;
    }
    if (flag != kTileCompressed || !DecompressLzf(payload + 1, size - 1, planar, interleaved.size())) {
        return false;
    }
    DelinearizeBytes(planar.data(), interleaved.data(), pixel_count, pixel_size);
    return true;
}

void FillWithDefaultPixel(const KraPlane& plane, SparseGrid& grid) {
    const Color32 color = DecodeKraPixel(plane.default_pixel.data(), plane);
    if (color.a == 0) {
        return;
    }
    for (int32_t y = 0; y < plane.canvas_h; ++y) {
        WriteGridRow(grid, y, 0, plane.canvas_w, [color](int32_t) { return color; });
    }
}

} // namespace

KraColorSpace ParseKraColorSpace(std::string_view name) noexcept {
    if (name == "RGBA16" || name == "RGBAU16") return KraColorSpace::Rgba16;
    if (name == "GRAYA") return KraColorSpace::GrayA8;
    if (name == "GRAYA16" || name == "GRAYAU16") return KraColorSpace::GrayA16;
    if (name == "ALPHA") return KraColorSpace::Alpha8;
    if (name == "RGBA" || name.empty()) return KraColorSpace::Rgba8;
    return KraColorSpace::Unsupported;
}

bool DecompressLzf(const uint8_t* src,
                   size_t src_len,
                   std::vector<uint8_t>& out,
                   size_t expected_len) {
    if (expected_len > kMaxKraTileBytes) {
        return false;
    }
    out.resize(expected_len);
    size_t ip = 0;
    size_t op = 0;

    while (ip < src_len) {
        uint32_t ctrl = src[ip++];
        if (ctrl < kLzfLiteralLimit) {
            const size_t lit_len = static_cast<size_t>(ctrl) + 1u;
            if (ip + lit_len > src_len || op + lit_len > expected_len) {
                return false;
            }
            std::memcpy(out.data() + op, src + ip, lit_len);
            ip += lit_len;
            op += lit_len;
        } else {
            size_t match_len = ctrl >> 5;
            size_t ref_offset = (static_cast<size_t>(ctrl & 0x1Fu) << 8) + 1u;
            if (match_len == kLzfLongMatchFlag) {
                if (ip >= src_len) {
                    return false;
                }
                match_len += src[ip++];
            }
            if (ip >= src_len) {
                return false;
            }
            ref_offset += src[ip++];
            match_len += 2u;

            if (ref_offset > op || op + match_len > expected_len) {
                return false;
            }
            size_t ref = op - ref_offset;
            for (size_t i = 0; i < match_len; ++i) {
                out[op++] = out[ref++];
            }
        }
    }
    return op == expected_len;
}

bool DecodeKraLayerData(const std::vector<uint8_t>& file_bytes, const KraPlane& plane, SparseGrid& grid) {
    size_t pos = 0;
    KraDataHeader header;
    if (!ReadDataHeader(file_bytes, pos, header) || header.pixel_size != PixelBytes(plane.color_space)
        || !IsSaneCoord(plane.offset_x) || !IsSaneCoord(plane.offset_y)) {
        return false;
    }
    const size_t pixel_size = static_cast<size_t>(header.pixel_size);
    if (plane.default_pixel.size() == pixel_size) {
        FillWithDefaultPixel(plane, grid);
    }

    const size_t pixel_count = static_cast<size_t>(header.tile_w) * static_cast<size_t>(header.tile_h);
    std::vector<uint8_t> planar;
    std::vector<uint8_t> interleaved(pixel_count * pixel_size);
    std::string_view line;
    for (int32_t t = 0; t < header.tile_count; ++t) {
        int32_t tx = 0;
        int32_t ty = 0;
        std::string_view comp_name;
        int32_t comp_size = 0;
        if (!ReadLine(file_bytes.data(), file_bytes.size(), pos, line)
            || !ParseTileHeaderLine(line, tx, ty, comp_name, comp_size) || !IsSaneCoord(tx) || !IsSaneCoord(ty)
            || pos + static_cast<size_t>(comp_size) > file_bytes.size()) {
            return false;
        }
        const uint8_t* payload = file_bytes.data() + pos;
        pos += static_cast<size_t>(comp_size);
        if (comp_name != "LZF"
            || !UnpackTile(payload, static_cast<size_t>(comp_size), pixel_count, pixel_size, planar, interleaved)) {
            return false;
        }

        const int32_t left = tx + plane.offset_x;
        const int32_t top = ty + plane.offset_y;
        const int32_t x0 = std::max(left, 0);
        const int32_t x1 = std::min(left + header.tile_w, plane.canvas_w);
        const int32_t y1 = std::min(top + header.tile_h, plane.canvas_h);
        for (int32_t y = std::max(top, 0); y < y1; ++y) {
            const uint8_t* row = interleaved.data()
                + static_cast<size_t>(y - top) * static_cast<size_t>(header.tile_w) * pixel_size;
            WriteGridRow(grid, y, x0, x1, [&](int32_t x) {
                return DecodeKraPixel(row + static_cast<size_t>(x - left) * pixel_size, plane);
            });
        }
    }
    grid.PruneEmptyTiles();
    return true;
}

} // namespace Draw
