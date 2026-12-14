#include "kra_tile_decoder.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>

namespace Draw {

namespace {

constexpr size_t kMaxKraTileBytes = 16u * 1024u * 1024u;
constexpr uint8_t kLzfLiteralLimit = 32;
constexpr uint8_t kLzfLongMatchFlag = 7;
constexpr uint8_t kMaxAlpha = 255;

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

Color32 DecodeKraPixel(const uint8_t* px, size_t pixel_size, KraColorSpace cs) noexcept {
    if (cs == KraColorSpace::Rgba8 && pixel_size >= 4) {
        return Color32(px[2], px[1], px[0], px[3]);
    }
    if (cs == KraColorSpace::Rgba16 && pixel_size >= 8) {
        const uint8_t b = px[1];
        const uint8_t g = px[3];
        const uint8_t r = px[5];
        const uint8_t a = px[7];
        return Color32(r, g, b, a);
    }
    if (cs == KraColorSpace::GrayA8 && pixel_size >= 2) {
        return Color32(px[0], px[0], px[0], px[1]);
    }
    if (cs == KraColorSpace::GrayA16 && pixel_size >= 4) {
        const uint8_t v = px[1];
        const uint8_t a = px[3];
        return Color32(v, v, v, a);
    }
    return Color32(0, 0, 0, 0);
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

} // namespace

KraColorSpace ParseKraColorSpace(std::string_view name) noexcept {
    if (name == "RGBA16" || name == "RGBAU16") return KraColorSpace::Rgba16;
    if (name == "GRAYA") return KraColorSpace::GrayA8;
    if (name == "GRAYA16" || name == "GRAYAU16") return KraColorSpace::GrayA16;
    if (name == "ALPHA") return KraColorSpace::Alpha8;
    return KraColorSpace::Rgba8;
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

bool DecodeKraLayerData(const std::vector<uint8_t>& file_bytes,
                        int32_t offset_x,
                        int32_t offset_y,
                        KraColorSpace color_space,
                        bool is_mask,
                        SparseGrid& grid) {
    size_t pos = 0;
    std::string_view line;
    int32_t version = 0;
    int32_t tile_w = 0;
    int32_t tile_h = 0;
    int32_t pixel_size = 0;
    int32_t tile_count = 0;

    while (ReadLine(file_bytes.data(), file_bytes.size(), pos, line)) {
        if (line.rfind("VERSION ", 0) == 0) {
            ParseInt(line.substr(8), version);
        } else if (line.rfind("TILEWIDTH ", 0) == 0) {
            ParseInt(line.substr(10), tile_w);
        } else if (line.rfind("TILEHEIGHT ", 0) == 0) {
            ParseInt(line.substr(11), tile_h);
        } else if (line.rfind("PIXELSIZE ", 0) == 0) {
            ParseInt(line.substr(10), pixel_size);
        } else if (line.rfind("DATA ", 0) == 0) {
            ParseInt(line.substr(5), tile_count);
            break;
        }
    }

    if (version != 2 || tile_w <= 0 || tile_h <= 0 || pixel_size <= 0 || tile_count < 0) {
        return false;
    }

    const size_t pixel_count = static_cast<size_t>(tile_w) * static_cast<size_t>(tile_h);
    const size_t raw_tile_bytes = pixel_count * static_cast<size_t>(pixel_size);
    if (raw_tile_bytes > kMaxKraTileBytes) {
        return false;
    }

    std::vector<uint8_t> planar;
    std::vector<uint8_t> interleaved(raw_tile_bytes);

    for (int32_t t = 0; t < tile_count; ++t) {
        if (!ReadLine(file_bytes.data(), file_bytes.size(), pos, line)) {
            return false;
        }
        int32_t tx = 0;
        int32_t ty = 0;
        std::string_view comp_name;
        int32_t comp_size = 0;
        if (!ParseTileHeaderLine(line, tx, ty, comp_name, comp_size)) {
            return false;
        }
        if (pos + static_cast<size_t>(comp_size) > file_bytes.size()) {
            return false;
        }
        const uint8_t* payload = file_bytes.data() + pos;
        pos += static_cast<size_t>(comp_size);

        if (comp_name == "NONE") {
            if (static_cast<size_t>(comp_size) != raw_tile_bytes) {
                return false;
            }
            std::memcpy(interleaved.data(), payload, raw_tile_bytes);
        } else if (comp_name == "LZF") {
            if (!DecompressLzf(payload, static_cast<size_t>(comp_size), planar, raw_tile_bytes)) {
                return false;
            }
            DelinearizeBytes(planar.data(), interleaved.data(), pixel_count, static_cast<size_t>(pixel_size));
        } else {
            return false;
        }

        for (int32_t py = 0; py < tile_h; ++py) {
            for (int32_t px = 0; px < tile_w; ++px) {
                const size_t idx = static_cast<size_t>(py) * static_cast<size_t>(tile_w) + static_cast<size_t>(px);
                const uint8_t* pdata = interleaved.data() + idx * static_cast<size_t>(pixel_size);
                if (is_mask) {
                    const uint8_t hide_alpha = static_cast<uint8_t>(kMaxAlpha - pdata[0]);
                    if (hide_alpha > 0) {
                        grid.SetPixel(tx + offset_x + px, ty + offset_y + py, Color32(0, 0, 0, hide_alpha));
                    }
                } else {
                    const Color32 color = DecodeKraPixel(pdata, static_cast<size_t>(pixel_size), color_space);
                    if (color.a > 0) {
                        grid.SetPixel(tx + offset_x + px, ty + offset_y + py, color);
                    }
                }
            }
        }
    }
    grid.PruneEmptyTiles();
    return true;
}

} // namespace Draw
