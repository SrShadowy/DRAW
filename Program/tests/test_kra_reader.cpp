#include "../src/io/file_manager.hpp"
#include "../src/io/kra_reader.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

uint32_t Crc32(const uint8_t* data, size_t len) noexcept {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

void PushU16Le(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>(v >> 8));
}

void PushU32Le(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

std::vector<uint8_t> BuildStoredZip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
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

std::vector<uint8_t> ToBytes(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

// Tile 64x64 NONE RGBA (BGRA na memoria do Krita)
std::vector<uint8_t> BuildKraTileFileNoneRgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    std::vector<uint8_t> out = ToBytes("VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE 4\nDATA 1\n0,0,NONE,16384\n");
    for (int i = 0; i < 64 * 64; ++i) {
        out.push_back(b);
        out.push_back(g);
        out.push_back(r);
        out.push_back(a);
    }
    return out;
}

// Tile 64x64 LZF (1 literal block per byte-plane? Use literal chunks of 32 bytes for planar BGRA)
std::vector<uint8_t> BuildKraTileFileLzfAlphaMask(uint8_t mask_val) {
    // 4096 bytes of mask_val encoded in LZF: 1 literal byte + backreference 4095 bytes
    // Wait: max LZF backreference is 255 + 9 = 264 bytes. Use 16 chunks of (ctrl=7 + 7=264) or simple literals of 32 bytes.
    std::vector<uint8_t> lzf;
    size_t remaining = 4096;
    while (remaining > 0) {
        const size_t chunk = std::min<size_t>(remaining, 32);
        lzf.push_back(static_cast<uint8_t>(chunk - 1));
        for (size_t i = 0; i < chunk; ++i) {
            lzf.push_back(mask_val);
        }
        remaining -= chunk;
    }
    std::vector<uint8_t> out = ToBytes(
        "VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE 1\nDATA 1\n0,0,LZF,"
        + std::to_string(lzf.size()) + "\n");
    out.insert(out.end(), lzf.begin(), lzf.end());
    return out;
}

void WriteBytesFile(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

int main(int, char**) {
    const std::string maindoc =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<DOC xmlns=\"http://www.calligra.org/DTD/krita\">\n"
        " <IMAGE width=\"64\" height=\"64\" x-res=\"200\" y-res=\"200\" colorspacename=\"RGBA\" name=\"proj\">\n"
        "  <layers>\n"
        "   <layer name=\"Topo\" nodetype=\"paintlayer\" filename=\"layer2\" opacity=\"128\" visible=\"1\" "
        "alphalock=\"1\" compositeop=\"multiply\" x=\"2\" y=\"3\"/>\n"
        "   <layer name=\"Contorno\" nodetype=\"shapelayer\" filename=\"layer3\" opacity=\"255\" visible=\"1\"/>\n"
        "   <layer name=\"Pasta\" nodetype=\"grouplayer\" opacity=\"255\" visible=\"1\" collapsed=\"1\">\n"
        "    <layers>\n"
        "     <layer name=\"Base &amp; Cor\" nodetype=\"paintlayer\" filename=\"layer1\" opacity=\"255\" visible=\"1\" x=\"0\" y=\"0\">\n"
        "      <masks>\n"
        "       <mask name=\"Mascara\" nodetype=\"transparencymask\" filename=\"mask1\" x=\"0\" y=\"0\"/>\n"
        "       <mask name=\"Nitidez\" nodetype=\"filtermask\" filename=\"mask2\" x=\"0\" y=\"0\"/>\n"
        "      </masks>\n"
        "     </layer>\n"
        "    </layers>\n"
        "   </layer>\n"
        "  </layers>\n"
        " </IMAGE>\n"
        "</DOC>\n";

    const auto zip_bytes = BuildStoredZip({
        {"mimetype", ToBytes("application/x-krita")},
        {"maindoc.xml", ToBytes(maindoc)},
        {"proj/layers/layer1", BuildKraTileFileNoneRgba(12, 34, 56, 255)},
        {"proj/layers/mask1", BuildKraTileFileLzfAlphaMask(55)},
        {"proj/layers/layer2", BuildKraTileFileNoneRgba(200, 150, 100, 255)},
    });

    const std::filesystem::path kra_path = std::filesystem::temp_directory_path() / "draw_test.kra";
    WriteBytesFile(kra_path, zip_bytes);

    Canvas canvas;
    FileManager fm;
    DrawLoadReport report;
    assert(fm.OpenDocument(kra_path.string(), canvas, &report) == Status::Success);
    // F46c: o que ficou de fora é contado, com nome e tipo; o resto abre como antes.
    assert(report.unsupported_items.size() == 2);
    assert(report.unsupported_items[0] == "Nitidez (máscara de filtro)");
    assert(report.unsupported_items[1] == "Contorno (camada vetorial)");
    assert(canvas.Width() == 64);
    assert(canvas.Height() == 64);
    assert(canvas.DPI() == 200.0);
    assert(canvas.LayerCount() == 3); // Base & Cor (bottom), Pasta, Topo (top)

    const Layer* base = canvas.GetLayer(0);
    const Layer* folder = canvas.GetLayer(1);
    const Layer* top = canvas.GetLayer(2);
    assert(base && folder && top);
    assert(base->Name() == "Base & Cor");
    assert(folder->Type() == LayerType::Folder);
    assert(folder->IsCollapsed());
    assert(base->ParentFolderId() == folder->Id());
    assert(base->HasMask());
    assert(base->MaskGrid().GetPixel(0, 0).a == 200); // 255 - 55

    const Color32 bpx = base->Grid().GetPixel(0, 0);
    assert(bpx.r == 12 && bpx.g == 34 && bpx.b == 56 && bpx.a == 255);

    assert(top->Name() == "Topo");
    assert(top->Mode() == BlendMode::Multiply);
    assert(top->IsLockTransparency());
    const Color32 tpx = top->Grid().GetPixel(2, 3);
    assert(tpx.r == 200 && tpx.g == 150 && tpx.b == 100 && tpx.a == 255);

    std::filesystem::remove(kra_path);

    // Corrupted KRA fails cleanly
    const std::filesystem::path bad_kra = std::filesystem::temp_directory_path() / "draw_bad.kra";
    WriteBytesFile(bad_kra, {'P', 'K', 3, 4, 0});
    assert(KraReader::LoadFromFile(bad_kra.string(), canvas) != Status::Success);
    std::filesystem::remove(bad_kra);

    return 0;
}
