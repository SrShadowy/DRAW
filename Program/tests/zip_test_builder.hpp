#pragma once
// Monta zips sintéticos (stored/deflate, little-endian, APPNOTE da PKWARE) para os testes do .bundle.

#include <zlib.h>
#include <cstdint>
#include <string>
#include <vector>

namespace ZipTest {

struct FileSpec {
    std::string name;
    std::vector<uint8_t> data;
    bool deflate = true;
    uint16_t flags = 0;
};

struct Le {
    std::vector<uint8_t> b;
    void U16(uint32_t v) {
        b.push_back(static_cast<uint8_t>(v));
        b.push_back(static_cast<uint8_t>(v >> 8));
    }
    void U32(uint32_t v) {
        U16(v & 0xFFFF);
        U16(v >> 16);
    }
    void Raw(const std::vector<uint8_t>& d) { b.insert(b.end(), d.begin(), d.end()); }
    void Text(const std::string& s) { b.insert(b.end(), s.begin(), s.end()); }
};

inline std::vector<uint8_t> RawDeflate(const std::vector<uint8_t>& in) {
    z_stream zs{};
    deflateInit2(&zs, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    std::vector<uint8_t> out(deflateBound(&zs, static_cast<uLong>(in.size())) + 16);
    zs.next_in = const_cast<Bytef*>(in.data());
    zs.avail_in = static_cast<uInt>(in.size());
    zs.next_out = out.data();
    zs.avail_out = static_cast<uInt>(out.size());
    deflate(&zs, Z_FINISH);
    out.resize(zs.total_out);
    deflateEnd(&zs);
    return out;
}

inline uint32_t Crc(const std::vector<uint8_t>& d) {
    return static_cast<uint32_t>(crc32(0L, d.data(), static_cast<uInt>(d.size())));
}

inline std::vector<uint8_t> BuildZip(const std::vector<FileSpec>& files) {
    Le out;
    Le dir;
    for (const FileSpec& f : files) {
        const std::vector<uint8_t> payload = f.deflate ? RawDeflate(f.data) : f.data;
        const uint16_t method = f.deflate ? 8 : 0;
        const uint32_t offset = static_cast<uint32_t>(out.b.size());
        out.U32(0x04034b50);
        out.U16(20);
        out.U16(f.flags);
        out.U16(method);
        out.U32(0);   // hora/data
        out.U32(Crc(f.data));
        out.U32(static_cast<uint32_t>(payload.size()));
        out.U32(static_cast<uint32_t>(f.data.size()));
        out.U16(static_cast<uint32_t>(f.name.size()));
        out.U16(0);
        out.Text(f.name);
        out.Raw(payload);

        dir.U32(0x02014b50);
        dir.U16(20);
        dir.U16(20);
        dir.U16(f.flags);
        dir.U16(method);
        dir.U32(0);
        dir.U32(Crc(f.data));
        dir.U32(static_cast<uint32_t>(payload.size()));
        dir.U32(static_cast<uint32_t>(f.data.size()));
        dir.U16(static_cast<uint32_t>(f.name.size()));
        dir.U16(0);
        dir.U16(0);
        dir.U16(0);
        dir.U16(0);
        dir.U32(0);
        dir.U32(offset);
        dir.Text(f.name);
    }
    const uint32_t dir_offset = static_cast<uint32_t>(out.b.size());
    out.Raw(dir.b);
    out.U32(0x06054b50);
    out.U16(0);
    out.U16(0);
    out.U16(static_cast<uint32_t>(files.size()));
    out.U16(static_cast<uint32_t>(files.size()));
    out.U32(static_cast<uint32_t>(dir.b.size()));
    out.U32(dir_offset);
    out.U16(0);
    return out.b;
}

inline std::vector<uint8_t> Bytes(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

} // namespace ZipTest
