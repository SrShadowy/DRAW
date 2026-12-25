#include "raster_image_codec.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string_view>

namespace Draw {

namespace {

constexpr int32_t kMaxRasterDimension = 32768;
constexpr int kRgbaChannels = 4;
constexpr int kRgbChannels = 3;
constexpr size_t kBmpFileHeaderBytes = 14;
constexpr size_t kBmpDibHeaderBytes = 40;
constexpr size_t kBmpTotalHeaderBytes = kBmpFileHeaderBytes + kBmpDibHeaderBytes;
constexpr uint16_t kBmpPlanes = 1;
constexpr uint16_t kBmpBits24 = 24;
constexpr uint16_t kBmpBits32 = 32;
constexpr uint32_t kBmpCompressionNone = 0;
constexpr int kPpmMaxChannelValue = 255;

std::mutex& CodecMutex() {
    static std::mutex m;
    return m;
}

RasterEncodeFn& ExternalEncodeFn() {
    static RasterEncodeFn fn = nullptr;
    return fn;
}

RasterDecodeFn& ExternalDecodeFn() {
    static RasterDecodeFn fn = nullptr;
    return fn;
}

bool EndsWithAsciiCaseInsensitive(std::string_view text, std::string_view suffix) noexcept {
    if (text.size() < suffix.size()) {
        return false;
    }
    const size_t offset = text.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(text[offset + i]);
        const unsigned char b = static_cast<unsigned char>(suffix[i]);
        if (std::tolower(a) != std::tolower(b)) {
            return false;
        }
    }
    return true;
}

void WriteLe16(uint8_t* dst, uint16_t val) noexcept {
    dst[0] = static_cast<uint8_t>(val & 0xFFu);
    dst[1] = static_cast<uint8_t>((val >> 8) & 0xFFu);
}

void WriteLe32(uint8_t* dst, uint32_t val) noexcept {
    dst[0] = static_cast<uint8_t>(val & 0xFFu);
    dst[1] = static_cast<uint8_t>((val >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t>((val >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t>((val >> 24) & 0xFFu);
}

uint16_t ReadLe16(const uint8_t* src) noexcept {
    return static_cast<uint16_t>(src[0]) | (static_cast<uint16_t>(src[1]) << 8);
}

uint32_t ReadLe32(const uint8_t* src) noexcept {
    return static_cast<uint32_t>(src[0])
        | (static_cast<uint32_t>(src[1]) << 8)
        | (static_cast<uint32_t>(src[2]) << 16)
        | (static_cast<uint32_t>(src[3]) << 24);
}

bool WriteBmp32(const std::string& filepath, const RasterImageBuffer& image) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const size_t expected = static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * kRgbaChannels;
    if (image.rgba8888.size() < expected) {
        return false;
    }

    const uint32_t row_bytes = static_cast<uint32_t>(image.width) * kRgbaChannels;
    const uint32_t image_bytes = row_bytes * static_cast<uint32_t>(image.height);
    const uint32_t file_size = static_cast<uint32_t>(kBmpTotalHeaderBytes) + image_bytes;

    uint8_t hdr[kBmpTotalHeaderBytes]{};
    hdr[0] = 'B';
    hdr[1] = 'M';
    WriteLe32(hdr + 2, file_size);
    WriteLe32(hdr + 10, static_cast<uint32_t>(kBmpTotalHeaderBytes));
    WriteLe32(hdr + 14, static_cast<uint32_t>(kBmpDibHeaderBytes));
    WriteLe32(hdr + 18, static_cast<uint32_t>(image.width));
    WriteLe32(hdr + 22, static_cast<uint32_t>(image.height));
    WriteLe16(hdr + 26, kBmpPlanes);
    WriteLe16(hdr + 28, kBmpBits32);
    WriteLe32(hdr + 30, kBmpCompressionNone);
    WriteLe32(hdr + 34, image_bytes);

    std::ofstream out(filepath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(hdr), sizeof(hdr));

    std::vector<uint8_t> row_bgra(row_bytes);
    for (int32_t y = image.height - 1; y >= 0; --y) {
        const uint8_t* src_row = image.rgba8888.data() + static_cast<size_t>(y) * row_bytes;
        for (int32_t x = 0; x < image.width; ++x) {
            const size_t i = static_cast<size_t>(x) * kRgbaChannels;
            row_bgra[i + 0] = src_row[i + 2];
            row_bgra[i + 1] = src_row[i + 1];
            row_bgra[i + 2] = src_row[i + 0];
            row_bgra[i + 3] = src_row[i + 3];
        }
        out.write(reinterpret_cast<const char*>(row_bgra.data()), row_bytes);
    }
    return out.good();
}

// Bytes de `pos` até o fim. O cabeçalho diz o tamanho da imagem: antes de reservar a memória, os
// pixels têm de caber no arquivo.
size_t BytesFrom(std::ifstream& file, std::streamoff pos) {
    file.seekg(0, std::ios::end);
    const std::streamoff end = file.tellg();
    file.seekg(pos, std::ios::beg);
    return file.good() && end > pos ? static_cast<size_t>(end - pos) : 0;
}

bool ReadBmp(std::ifstream& file, RasterImageBuffer& out_image) {
    uint8_t hdr[kBmpTotalHeaderBytes]{};
    file.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
    if (file.gcount() != static_cast<std::streamsize>(sizeof(hdr)) || hdr[0] != 'B' || hdr[1] != 'M') {
        return false;
    }

    const uint32_t pixel_offset = ReadLe32(hdr + 10);
    const uint32_t dib_size = ReadLe32(hdr + 14);
    const int32_t w = static_cast<int32_t>(ReadLe32(hdr + 18));
    const int32_t raw_h = static_cast<int32_t>(ReadLe32(hdr + 22));
    const uint16_t bpp = ReadLe16(hdr + 28);
    const uint32_t compression = ReadLe32(hdr + 30);

    const bool top_down = raw_h < 0;
    const int32_t h = top_down ? -raw_h : raw_h;
    if (dib_size < kBmpDibHeaderBytes || w <= 0 || h <= 0 || w > kMaxRasterDimension || h > kMaxRasterDimension) {
        return false;
    }
    if (compression != kBmpCompressionNone || (bpp != kBmpBits24 && bpp != kBmpBits32)) {
        return false;
    }

    const int bytes_per_pixel = (bpp == kBmpBits32) ? kRgbaChannels : kRgbChannels;
    const size_t row_stride = ((static_cast<size_t>(w) * bytes_per_pixel) + 3u) & ~size_t(3u);

    if (row_stride * static_cast<size_t>(h) > BytesFrom(file, static_cast<std::streamoff>(pixel_offset))) {
        return false;
    }

    out_image.width = w;
    out_image.height = h;
    out_image.rgba8888.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * kRgbaChannels);

    std::vector<uint8_t> row_buf(row_stride);
    for (int32_t row_idx = 0; row_idx < h; ++row_idx) {
        file.read(reinterpret_cast<char*>(row_buf.data()), static_cast<std::streamsize>(row_stride));
        if (!file.good()) {
            return false;
        }
        const int32_t dst_y = top_down ? row_idx : (h - 1 - row_idx);
        uint8_t* dst = out_image.rgba8888.data()
            + static_cast<size_t>(dst_y) * static_cast<size_t>(w) * kRgbaChannels;
        for (int32_t x = 0; x < w; ++x) {
            const size_t s = static_cast<size_t>(x) * bytes_per_pixel;
            const size_t d = static_cast<size_t>(x) * kRgbaChannels;
            dst[d + 0] = row_buf[s + 2];
            dst[d + 1] = row_buf[s + 1];
            dst[d + 2] = row_buf[s + 0];
            dst[d + 3] = (bpp == kBmpBits32) ? row_buf[s + 3] : static_cast<uint8_t>(kPpmMaxChannelValue);
        }
    }
    return true;
}

bool WritePpmP6(const std::string& filepath, const RasterImageBuffer& image) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const size_t pixel_count = static_cast<size_t>(image.width) * static_cast<size_t>(image.height);
    if (image.rgba8888.size() < pixel_count * kRgbaChannels) {
        return false;
    }

    std::ofstream out(filepath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << "P6\n" << image.width << " " << image.height << "\n" << kPpmMaxChannelValue << "\n";

    std::vector<uint8_t> rgb(pixel_count * kRgbChannels);
    for (size_t i = 0; i < pixel_count; ++i) {
        const size_t s = i * kRgbaChannels;
        const size_t d = i * kRgbChannels;
        rgb[d + 0] = image.rgba8888[s + 0];
        rgb[d + 1] = image.rgba8888[s + 1];
        rgb[d + 2] = image.rgba8888[s + 2];
    }
    out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    return out.good();
}

bool ReadPpmToken(std::ifstream& file, std::string& token) {
    token.clear();
    char ch = 0;
    while (file.get(ch)) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            continue;
        }
        if (ch == '#') {
            std::string comment;
            std::getline(file, comment);
            continue;
        }
        token.push_back(ch);
        break;
    }
    while (file.get(ch)) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            return !token.empty();
        }
        token.push_back(ch);
    }
    return !token.empty();
}

bool ReadPpmP6(std::ifstream& file, RasterImageBuffer& out_image) {
    std::string magic, w_str, h_str, max_str;
    if (!ReadPpmToken(file, magic) || magic != "P6"
        || !ReadPpmToken(file, w_str)
        || !ReadPpmToken(file, h_str)
        || !ReadPpmToken(file, max_str)) {
        return false;
    }

    int32_t w = 0, h = 0, max_val = 0;
    const auto r1 = std::from_chars(w_str.data(), w_str.data() + w_str.size(), w);
    const auto r2 = std::from_chars(h_str.data(), h_str.data() + h_str.size(), h);
    const auto r3 = std::from_chars(max_str.data(), max_str.data() + max_str.size(), max_val);
    if (r1.ec != std::errc{} || r2.ec != std::errc{} || r3.ec != std::errc{}) {
        return false;
    }
    if (w <= 0 || h <= 0 || w > kMaxRasterDimension || h > kMaxRasterDimension || max_val != kPpmMaxChannelValue) {
        return false;
    }

    const size_t pixel_count = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (pixel_count * kRgbChannels > BytesFrom(file, file.tellg())) {
        return false;
    }
    std::vector<uint8_t> rgb(pixel_count * kRgbChannels);
    file.read(reinterpret_cast<char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    if (!file.good()) {
        return false;
    }

    out_image.width = w;
    out_image.height = h;
    out_image.rgba8888.resize(pixel_count * kRgbaChannels);
    for (size_t i = 0; i < pixel_count; ++i) {
        const size_t s = i * kRgbChannels;
        const size_t d = i * kRgbaChannels;
        out_image.rgba8888[d + 0] = rgb[s + 0];
        out_image.rgba8888[d + 1] = rgb[s + 1];
        out_image.rgba8888[d + 2] = rgb[s + 2];
        out_image.rgba8888[d + 3] = static_cast<uint8_t>(kPpmMaxChannelValue);
    }
    return true;
}

} // namespace

void RegisterRasterImageCodec(RasterEncodeFn encode_fn, RasterDecodeFn decode_fn) {
    std::lock_guard<std::mutex> lock(CodecMutex());
    ExternalEncodeFn() = encode_fn;
    ExternalDecodeFn() = decode_fn;
}

bool EncodeRasterImageFile(
    const std::string& filepath,
    const RasterImageBuffer& image,
    int quality
) {
    RasterEncodeFn fn = nullptr;
    {
        std::lock_guard<std::mutex> lock(CodecMutex());
        fn = ExternalEncodeFn();
    }
    if (fn) {
        return fn(filepath, image, quality);
    }
    if (EndsWithAsciiCaseInsensitive(filepath, ".ppm")) {
        return WritePpmP6(filepath, image);
    }
    if (EndsWithAsciiCaseInsensitive(filepath, ".bmp")) {
        return WriteBmp32(filepath, image);
    }
    return false;
}

bool DecodeRasterImageFile(
    const std::string& filepath,
    RasterImageBuffer& out_image
) {
    RasterDecodeFn fn = nullptr;
    {
        std::lock_guard<std::mutex> lock(CodecMutex());
        fn = ExternalDecodeFn();
    }
    if (fn) {
        return fn(filepath, out_image);
    }

    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    char sig[2]{};
    file.read(sig, sizeof(sig));
    file.clear();
    file.seekg(0, std::ios::beg);
    if (sig[0] == 'B' && sig[1] == 'M') {
        return ReadBmp(file, out_image);
    }
    if (sig[0] == 'P' && sig[1] == '6') {
        return ReadPpmP6(file, out_image);
    }
    return false;
}

} // namespace Draw
