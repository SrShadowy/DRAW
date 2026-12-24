#include "sai1_reader.hpp"
#include <vector>
#include <cstring>

namespace Draw {

Status Sai1Reader::ValidateTiffHeader(std::ifstream& file, TiffHeader& out_header) {
    file.seekg(0, std::ios::beg);
    file.read(reinterpret_cast<char*>(&out_header), sizeof(TiffHeader));
    if (file.gcount() != sizeof(TiffHeader)) {
        return Status::IOError;
    }

    // Assinatura 'II' e Magic 42 conforme o formato do arquivo
    if (out_header.byte_order != Sai1Tags::MAGIC_LITTLE_ENDIAN ||
        out_header.magic != Sai1Tags::TIFF_VERSION) {
        return Status::UnsupportedVersion;
    }

    return Status::Success;
}

Status Sai1Reader::VerifySoftwareTag(std::ifstream& file, uint32_t offset) {
    file.seekg(offset, std::ios::beg);
    char buf[18];
    file.read(buf, 18);
    if (file.gcount() != 18) {
        return Status::CorruptedData;
    }

    // Compara com a assinatura original "PaintTool SAI 1.0"
    if (std::memcmp(buf, "PaintTool SAI 1.0", 17) != 0) {
        return Status::UnsupportedVersion;
    }

    return Status::Success;
}

Status Sai1Reader::LoadFromFile(const std::string& filepath, Canvas& out_canvas) {
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        return Status::IOError;
    }

    TiffHeader header;
    Status status = ValidateTiffHeader(file, header);
    if (!IsOk(status)) {
        return status;
    }

    // Posiciona no primeiro IFD (Image File Directory)
    file.seekg(header.ifd_offset, std::ios::beg);

    uint16_t num_entries = 0;
    if (!file.read(reinterpret_cast<char*>(&num_entries), sizeof(num_entries))) {
        return Status::IOError;
    }

    bool is_sai_software = false;
    uint32_t width = 1024, height = 768;
    double dpi = 300.0;

    for (uint16_t i = 0; i < num_entries; ++i) {
        TiffEntry entry;
        file.read(reinterpret_cast<char*>(&entry), sizeof(TiffEntry));

        if (entry.tag == Sai1Tags::TAG_SOFTWARE) {
            if (IsOk(VerifySoftwareTag(file, entry.value_offset))) {
                is_sai_software = true;
            }
        } else if (entry.tag == 256) { // ImageWidth TIFF padrão
            width = entry.value_offset;
        } else if (entry.tag == 257) { // ImageLength TIFF padrão
            height = entry.value_offset;
        }
    }

    if (!is_sai_software) {
        return Status::UnsupportedVersion;
    }

    if (width == 0 || width > static_cast<uint32_t>(kMaxCanvasDimensionPx) 
    || height == 0 || height > static_cast<uint32_t>(kMaxCanvasDimensionPx)) 
    {
        return Status::CorruptedData;
    }

    // Inicializa canvas com as dimensões legadas
    out_canvas = Canvas(width, height, dpi);

    return Status::Success;
}

} // namespace Draw
