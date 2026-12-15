#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include "chunk_tags.hpp"
#include <string>
#include <fstream>

namespace Draw {

// Decodificador de arquivos legados .sai (Paint Tool SAI 1.x baseado em TIFF)
class Sai1Reader {
public:
    Sai1Reader() noexcept = default;
    ~Sai1Reader() noexcept = default;

    // Carrega um arquivo .sai legado
    Status LoadFromFile(const std::string& filepath, Canvas& out_canvas);

private:
    struct TiffHeader {
        uint16_t byte_order = 0; // 0x4949 ('II')
        uint16_t magic = 0;      // 42
        uint32_t ifd_offset = 0;
    };

    struct TiffEntry {
        uint16_t tag = 0;
        uint16_t type = 0;
        uint32_t count = 0;
        uint32_t value_offset = 0;
    };

    Status ValidateTiffHeader(std::ifstream& file, TiffHeader& out_header);
    Status VerifySoftwareTag(std::ifstream& file, uint32_t offset);
};

} // namespace Draw
