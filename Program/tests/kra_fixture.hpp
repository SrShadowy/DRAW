#pragma once

// Monta arquivos .kra na memória para os testes. O formato dos ladrilhos é o dos arquivos gravados
// pelo Krita (conferido em 82.925 ladrilhos de 22 arquivos): um byte antes dos dados diz se estão
// comprimidos (1: LZF, canais separados) ou crus (0: pixels inteiros).

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace KraFixture {

using Bytes = std::vector<uint8_t>;
using Files = std::vector<std::pair<std::string, Bytes>>;

inline constexpr int kTileSide = 64;

inline uint32_t Crc32(const uint8_t* data, size_t len) noexcept {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

inline void PushU16Le(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>(v >> 8));
}

inline void PushU32Le(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

inline std::vector<uint8_t> BuildStoredZip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
    std::vector<uint8_t> zip;
    std::vector<uint32_t> offsets;
    std::vector<uint32_t> crcs;

    for (const auto& [name, data] : files) {
        offsets.push_back(static_cast<uint32_t>(zip.size()));
        const uint32_t crc = Crc32(data.data(), data.size());
        crcs.push_back(crc);

        PushU32Le(zip, 0x04034B50u);
        PushU16Le(zip, 20);
        PushU16Le(zip, 0);
        PushU16Le(zip, 0); // stored
        PushU16Le(zip, 0);
        PushU16Le(zip, 0);
        PushU32Le(zip, crc);
        PushU32Le(zip, static_cast<uint32_t>(data.size()));
        PushU32Le(zip, static_cast<uint32_t>(data.size()));
        PushU16Le(zip, static_cast<uint16_t>(name.size()));
        PushU16Le(zip, 0);
        zip.insert(zip.end(), name.begin(), name.end());
        zip.insert(zip.end(), data.begin(), data.end());
    }

    const uint32_t cd_offset = static_cast<uint32_t>(zip.size());
    for (size_t i = 0; i < files.size(); ++i) {
        const auto& [name, data] = files[i];
        PushU32Le(zip, 0x02014B50u);
        PushU16Le(zip, 20);
        PushU16Le(zip, 20);
        PushU16Le(zip, 0);
        PushU16Le(zip, 0);
        PushU16Le(zip, 0);
        PushU16Le(zip, 0);
        PushU32Le(zip, crcs[i]);
        PushU32Le(zip, static_cast<uint32_t>(data.size()));
        PushU32Le(zip, static_cast<uint32_t>(data.size()));
        PushU16Le(zip, static_cast<uint16_t>(name.size()));
        PushU16Le(zip, 0);
        PushU16Le(zip, 0);
        PushU16Le(zip, 0);
        PushU16Le(zip, 0);
        PushU32Le(zip, 0);
        PushU32Le(zip, offsets[i]);
        zip.insert(zip.end(), name.begin(), name.end());
    }
    const uint32_t cd_size = static_cast<uint32_t>(zip.size()) - cd_offset;

    PushU32Le(zip, 0x06054B50u);
    PushU16Le(zip, 0);
    PushU16Le(zip, 0);
    PushU16Le(zip, static_cast<uint16_t>(files.size()));
    PushU16Le(zip, static_cast<uint16_t>(files.size()));
    PushU32Le(zip, cd_size);
    PushU32Le(zip, cd_offset);
    PushU16Le(zip, 0);
    return zip;
}

inline std::vector<uint8_t> ToBytes(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

inline Bytes TileFile(int pixel_size, const std::string& position, const Bytes& payload) {
    Bytes out = ToBytes("VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE " + std::to_string(pixel_size) +
                        "\nDATA 1\n" + position + ",LZF," + std::to_string(payload.size()) + "\n");
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

// Um ladrilho cru com a mesma cor em todos os pixels (bytes na ordem do Krita: BGRA).
inline Bytes RawTile(const Bytes& pixel, const std::string& position = "0,0") {
    Bytes payload = {0};
    for (int i = 0; i < kTileSide * kTileSide; ++i) {
        payload.insert(payload.end(), pixel.begin(), pixel.end());
    }
    return TileFile(static_cast<int>(pixel.size()), position, payload);
}

// O mesmo, comprimido: canais separados, em trechos literais de 32 bytes do LZF.
inline Bytes LzfTile(const Bytes& pixel, const std::string& position = "0,0") {
    constexpr int kLiteral = 32;
    Bytes payload = {1};
    for (const uint8_t channel : pixel) {
        for (int n = 0; n < kTileSide * kTileSide; n += kLiteral) {
            payload.push_back(kLiteral - 1);
            payload.insert(payload.end(), kLiteral, channel);
        }
    }
    return TileFile(static_cast<int>(pixel.size()), position, payload);
}

inline std::string MainDoc(const std::string& layers, const std::string& size = "width=\"64\" height=\"64\"") {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<DOC>\n <IMAGE " + size +
           " x-res=\"200\" y-res=\"200\" colorspacename=\"RGBA\" name=\"proj\">\n<layers>" + layers +
           "</layers>\n</IMAGE>\n</DOC>\n";
}

inline Bytes Document(const std::string& layers, Files files, const std::string& size = "width=\"64\" height=\"64\"") {
    files.insert(files.begin(), {"maindoc.xml", ToBytes(MainDoc(layers, size))});
    files.insert(files.begin(), {"mimetype", ToBytes("application/x-krita")});
    return BuildStoredZip(files);
}

inline void WriteBytes(const std::filesystem::path& path, const Bytes& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

} // namespace KraFixture
