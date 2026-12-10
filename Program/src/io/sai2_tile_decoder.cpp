#include "sai2_tile_decoder.hpp"
#include <cstring>

namespace Draw::Sai2Codec {

namespace {

void WriteSolidBlock(
    Layer& layer,
    int32_t base_x,
    int32_t base_y,
    int32_t canvas_w,
    int32_t canvas_h,
    Color32 solid_col
) {
    if (solid_col.a == 0) {
        return;
    }

    for (int py = 0; py < kSaiSubTileSize; ++py) {
        const int32_t gy = base_y + py;
        if (gy < 0 || gy >= canvas_h) {
            continue;
        }

        const int32_t t_ty = gy / Tile::SIZE;
        const int32_t ly = gy % Tile::SIZE;

        for (int px = 0; px < kSaiSubTileSize; ++px) {
            const int32_t gx = base_x + px;
            if (gx < 0 || gx >= canvas_w) {
                continue;
            }

            Tile* tile = layer.Grid().GetOrCreateTile(gx / Tile::SIZE, t_ty);
            if (tile) {
                tile->SetPixel(gx % Tile::SIZE, ly, solid_col);
                tile->MarkDirty();
            }
        }
    }
}

void WritePixelBlock(
    Layer& layer,
    int32_t base_x,
    int32_t base_y,
    int32_t canvas_w,
    int32_t canvas_h,
    const Color32 pixels[kSaiSubTileSize][kSaiSubTileSize]
) {
    for (int py = 0; py < kSaiSubTileSize; ++py) {
        const int32_t gy = base_y + py;
        if (gy < 0 || gy >= canvas_h) {
            continue;
        }

        const int32_t t_ty = gy / Tile::SIZE;
        const int32_t ly = gy % Tile::SIZE;

        for (int px = 0; px < kSaiSubTileSize; ++px) {
            const int32_t gx = base_x + px;
            if (gx < 0 || gx >= canvas_w) {
                continue;
            }

            const Color32 col = pixels[py][px];
            if (col.a == 0) {
                continue;
            }

            Tile* tile = layer.Grid().GetOrCreateTile(gx / Tile::SIZE, t_ty);
            if (tile) {
                tile->SetPixel(gx % Tile::SIZE, ly, col);
                tile->MarkDirty();
            }
        }
    }
}

bool DecodeSolidTileOp(
    const uint8_t* rdata,
    size_t rsz,
    size_t& rpos,
    int32_t cur_x,
    int32_t tile_y,
    int32_t canvas_w,
    int32_t canvas_h,
    Layer& layer
) {
    if (rpos + 10 > rsz) {
        return false;
    }

    uint16_t b = 0;
    uint16_t g = 0;
    uint16_t r = 0;
    uint16_t a = 0;
    std::memcpy(&b, &rdata[rpos + 2], 2);
    std::memcpy(&g, &rdata[rpos + 4], 2);
    std::memcpy(&r, &rdata[rpos + 6], 2);
    std::memcpy(&a, &rdata[rpos + 8], 2);
    rpos += 10;

    const Color32 solid_col = Unpremultiply14BitToColor32(b, g, r, a);
    WriteSolidBlock(layer, cur_x * kSaiSubTileSize, tile_y * kSaiSubTileSize, canvas_w, canvas_h, solid_col);
    return true;
}

bool DecodeCompressedTileOp(
    const uint8_t* rdata,
    size_t rsz,
    size_t& rpos,
    int32_t cur_x,
    int32_t tile_y,
    int32_t canvas_w,
    int32_t canvas_h,
    Layer& layer
) {
    if (rpos + 4 > rsz) {
        return false;
    }

    uint16_t clen = 0;
    std::memcpy(&clen, &rdata[rpos + 2], 2);
    rpos += 4;
    if (rpos + clen > rsz) {
        return false;
    }

    int16_t deltas[kSaiChannelCount][kSaiSubTilePixelCount];
    if (DecodeTileExpGolomb(&rdata[rpos], clen, deltas)) {
        Color32 tile_px[kSaiSubTileSize][kSaiSubTileSize];
        ReconstructTile(deltas, tile_px);
        WritePixelBlock(layer, cur_x * kSaiSubTileSize, tile_y * kSaiSubTileSize, canvas_w, canvas_h, tile_px);
    }

    rpos += clen;
    return true;
}

} // namespace

std::string Utf16ToUtf8(const char16_t* u16, size_t len) {
    std::string out;
    out.reserve(len);

    for (size_t i = 0; i < len; ++i) {
        uint32_t cp = static_cast<uint16_t>(u16[i]);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < len) {
            const uint32_t trail = static_cast<uint16_t>(u16[i + 1]);
            if (trail >= 0xDC00 && trail <= 0xDFFF) {
                cp = 0x10000 + (((cp - 0xD800) << 10) | (trail - 0xDC00));
                ++i;
            }
        }

        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    return out;
}

void DecodeLpixRow(
    const uint8_t* rdata,
    size_t rsz,
    int32_t start_tile_x,
    int32_t tile_y,
    int32_t canvas_w,
    int32_t canvas_h,
    Layer& layer
) {
    size_t rpos = 0;
    int32_t cur_x = start_tile_x;

    while (rpos + 2 <= rsz) {
        if (rdata[rpos] != kLpixRowMarker) {
            break;
        }

        const uint8_t op = rdata[rpos + 1] & kLpixOpMask;

        if (op == kLpixOpSkipEmpty) {
            if (rpos + 4 > rsz) {
                break;
            }
            uint16_t cnt = 0;
            std::memcpy(&cnt, &rdata[rpos + 2], 2);
            cur_x += static_cast<int32_t>(cnt) + 1;
            rpos += 4;
        } else if (op == kLpixOpRowEnd) {
            rpos += 2;
            break;
        } else if (op == kLpixOpSolidTile) {
            if (!DecodeSolidTileOp(rdata, rsz, rpos, cur_x, tile_y, canvas_w, canvas_h, layer)) {
                break;
            }
            cur_x += 1;
        } else if (op == kLpixOpCompressedTile) {
            if (!DecodeCompressedTileOp(rdata, rsz, rpos, cur_x, tile_y, canvas_w, canvas_h, layer)) {
                break;
            }
            cur_x += 1;
        } else {
            break;
        }
    }
}

} // namespace Draw::Sai2Codec
