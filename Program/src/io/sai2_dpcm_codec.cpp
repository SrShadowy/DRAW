#include "sai2_dpcm_codec.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace Draw::Sai2Codec {

namespace {

constexpr int kMaxZeroRunLen = 135;
constexpr int kMinZeroRunLen = 8;

uint8_t Convert14BitAlphaTo8Bit(int alpha14) noexcept {
    const int clamped = std::clamp(alpha14, 0, kSai14BitMax);
    return static_cast<uint8_t>((clamped * 255 + kSai14BitHalf) / kSai14BitMax);
}

void ComputeTileDeltas14Bit(
    const Color32 pixels[kSaiSubTileSize][kSaiSubTileSize],
    int16_t deltas[kSaiChannelCount][kSaiSubTilePixelCount]
) noexcept {
    int prev_row[kSaiSubTileSize][kSaiChannelCount] = {};

    for (int y = 0; y < kSaiSubTileSize; ++y) {
        int left[kSaiChannelCount] = {0, 0, 0, 0};
        int top_left[kSaiChannelCount] = {0, 0, 0, 0};

        for (int x = 0; x < kSaiSubTileSize; ++x) {
            const int top[kSaiChannelCount] = {
                prev_row[x][0],
                prev_row[x][1],
                prev_row[x][2],
                prev_row[x][3]
            };

            const int a14 = (static_cast<int>(pixels[y][x].a) * kSai14BitMax + 127) / 255;
            const int r14 = (static_cast<int>(pixels[y][x].r) * a14 + 127) / 255;
            const int g14 = (static_cast<int>(pixels[y][x].g) * a14 + 127) / 255;
            const int b14 = (static_cast<int>(pixels[y][x].b) * a14 + 127) / 255;
            const int cur[kSaiChannelCount] = {b14, g14, r14, a14};

            for (int c = 0; c < kSaiChannelCount; ++c) {
                const int p = std::clamp(left[c] + top[c] - top_left[c], 0, kSai14BitMax);
                deltas[c][y * kSaiSubTileSize + x] = static_cast<int16_t>(cur[c] - p);
                top_left[c] = top[c];
                left[c] = cur[c];
                prev_row[x][c] = cur[c];
            }
        }
    }
}

void EmitBits(std::vector<uint8_t>& out_bits, uint32_t val, int count) {
    for (int i = 0; i < count; ++i) {
        out_bits.push_back(static_cast<uint8_t>((val >> i) & 1u));
    }
}

std::vector<uint8_t> PackBitsToBytes(const std::vector<uint8_t>& bits) {
    const size_t byte_count = (bits.size() + 7) / 8;
    std::vector<uint8_t> bytes(byte_count, 0);
    for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i]) {
            bytes[i / 8] |= static_cast<uint8_t>(1u << (i % 8));
        }
    }
    return bytes;
}

uint32_t ReadLittleEndianDword(const uint8_t* cdata, size_t clen, size_t& pos) noexcept {
    if (pos + 4 <= clen) {
        uint32_t v = 0;
        std::memcpy(&v, cdata + pos, 4);
        pos += 4;
        return v;
    }

    if (pos < clen) {
        uint32_t v = 0;
        const size_t rem = clen - pos;
        std::memcpy(&v, cdata + pos, rem);
        pos = clen;
        return v;
    }

    return 0;
}

bool DecodeExpGolombChannel(
    const uint8_t* cdata,
    size_t clen,
    size_t& pos,
    uint64_t& bit_buf,
    int& bit_cnt,
    int16_t* out_channel
) noexcept {
    int px = 0;
    while (px < kSaiSubTilePixelCount) {
        if (bit_cnt < 32) {
            const uint64_t v = ReadLittleEndianDword(cdata, clen, pos);
            bit_buf |= (v << bit_cnt);
            bit_cnt += 32;
        }

        const uint64_t lowest_set = bit_buf & (~bit_buf + 1);
        if (lowest_set == 0) {
            return false;
        }

        const int rdx = __builtin_ctzll(lowest_set);
        const int eax = rdx * 2;
        bit_buf >>= (rdx + 1);
        const int r11d = static_cast<int>(bit_buf & 1) | eax;
        bit_buf >>= 1;
        bit_cnt -= (rdx + 2);

        if (r11d == 0) {
            out_channel[px] = 0;
            ++px;
        } else if (r11d <= 14) {
            const int k = r11d;
            const int sign_bit = static_cast<int>((bit_buf >> k) & 1);
            const int mag_bits = static_cast<int>(bit_buf & ((1ULL << k) - 1ULL));
            int val = ((1 << k) | mag_bits) - 1;
            if (sign_bit) {
                val = -val;
            }
            bit_buf >>= (k + 1);
            bit_cnt -= (k + 1);
            out_channel[px] = static_cast<int16_t>(val);
            ++px;
        } else if (r11d == 15) {
            const int cnt = static_cast<int>(bit_buf & 0x7F) + kMinZeroRunLen;
            bit_buf >>= 7;
            bit_cnt -= 7;
            for (int i = 0; i < cnt && px < kSaiSubTilePixelCount; ++i) {
                out_channel[px] = 0;
                ++px;
            }
        } else {
            return false;
        }
    }

    return true;
}

} // namespace

Color32 Unpremultiply14BitToColor32(int b14, int g14, int r14, int a14) noexcept {
    const uint8_t a8 = Convert14BitAlphaTo8Bit(a14);
    if (a14 <= 0) {
        return Color32(0, 0, 0, a8);
    }

    const int half_a = a14 / 2;
    const uint8_t r8 = static_cast<uint8_t>(std::clamp((r14 * 255 + half_a) / a14, 0, 255));
    const uint8_t g8 = static_cast<uint8_t>(std::clamp((g14 * 255 + half_a) / a14, 0, 255));
    const uint8_t b8 = static_cast<uint8_t>(std::clamp((b14 * 255 + half_a) / a14, 0, 255));
    return Color32(r8, g8, b8, a8);
}

std::vector<uint8_t> EncodeTileDPCM(const Color32 pixels[kSaiSubTileSize][kSaiSubTileSize]) {
    int16_t deltas[kSaiChannelCount][kSaiSubTilePixelCount];
    ComputeTileDeltas14Bit(pixels, deltas);

    std::vector<uint8_t> out_bits;
    for (int ch = 0; ch < kSaiChannelCount; ++ch) {
        int px = 0;
        while (px < kSaiSubTilePixelCount) {
            if (deltas[ch][px] == 0) {
                int run = 0;
                while (px + run < kSaiSubTilePixelCount && deltas[ch][px + run] == 0) {
                    ++run;
                }
                if (run >= kMinZeroRunLen) {
                    const int take = std::min(run, kMaxZeroRunLen);
                    EmitBits(out_bits, 0, 7);
                    EmitBits(out_bits, 1, 1);
                    EmitBits(out_bits, 1, 1);
                    EmitBits(out_bits, static_cast<uint32_t>(take - kMinZeroRunLen), 7);
                    px += take;
                } else {
                    EmitBits(out_bits, 1, 1);
                    EmitBits(out_bits, 0, 1);
                    ++px;
                }
                continue;
            }

            const int d = deltas[ch][px];
            const uint32_t sign = (d < 0) ? 1u : 0u;
            const uint32_t mag = static_cast<uint32_t>(std::abs(d));
            const int k = 31 - __builtin_clz(mag + 1);
            const uint32_t mag_bits = (mag + 1) & ((1u << k) - 1u);
            EmitBits(out_bits, 0, k / 2);
            EmitBits(out_bits, 1, 1);
            EmitBits(out_bits, static_cast<uint32_t>(k % 2), 1);
            EmitBits(out_bits, mag_bits, k);
            EmitBits(out_bits, sign, 1);
            ++px;
        }
    }

    return PackBitsToBytes(out_bits);
}

bool DecodeTileExpGolomb(
    const uint8_t* cdata,
    size_t clen,
    int16_t deltas[kSaiChannelCount][kSaiSubTilePixelCount]
) {
    size_t pos = 0;
    uint64_t bit_buf = 0;
    int bit_cnt = 0;

    for (int ch = 0; ch < kSaiChannelCount; ++ch) {
        if (!DecodeExpGolombChannel(cdata, clen, pos, bit_buf, bit_cnt, deltas[ch])) {
            return false;
        }
    }

    return true;
}

void ReconstructTile(
    const int16_t deltas[kSaiChannelCount][kSaiSubTilePixelCount],
    Color32 out_px[kSaiSubTileSize][kSaiSubTileSize]
) {
    int prev_row[kSaiSubTileSize][kSaiChannelCount] = {};

    for (int y = 0; y < kSaiSubTileSize; ++y) {
        int left[kSaiChannelCount] = {0, 0, 0, 0};
        int top_left[kSaiChannelCount] = {0, 0, 0, 0};
        int cur_row[kSaiSubTileSize][kSaiChannelCount] = {};

        for (int x = 0; x < kSaiSubTileSize; ++x) {
            const int px_idx = y * kSaiSubTileSize + x;
            const int top[kSaiChannelCount] = {
                prev_row[x][0],
                prev_row[x][1],
                prev_row[x][2],
                prev_row[x][3]
            };

            int res16[kSaiChannelCount];
            for (int c = 0; c < kSaiChannelCount; ++c) {
                const int pred = std::clamp(left[c] + top[c] - top_left[c], 0, kSai14BitMax);
                res16[c] = static_cast<int16_t>(pred + deltas[c][px_idx]);
            }

            const int alpha = res16[3];
            int clamped[kSaiChannelCount];
            for (int c = 0; c < kSaiChannelCount; ++c) {
                const int capped = std::min(alpha, res16[c]);
                clamped[c] = std::clamp(capped, 0, kSai14BitMax);
            }

            out_px[y][x] = Unpremultiply14BitToColor32(clamped[0], clamped[1], clamped[2], clamped[3]);

            for (int c = 0; c < kSaiChannelCount; ++c) {
                left[c] = res16[c];
                top_left[c] = top[c];
                cur_row[x][c] = clamped[c];
            }
        }

        std::memcpy(prev_row, cur_row, sizeof(prev_row));
    }
}

} // namespace Draw::Sai2Codec
