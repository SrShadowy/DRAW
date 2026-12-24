#include "gbr_reader.hpp"
#include "big_endian_cursor.hpp"
#include "utf16_text.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <cstdlib>
#include <fstream>

namespace Draw {
namespace {

constexpr uint32_t kGbrVersion1 = 1;
constexpr uint32_t kGbrVersion2 = 2;
constexpr uint32_t kGbrMagic = 0x47494D50;          // "GIMP"
constexpr std::size_t kGbrV1HeaderBytes = 20;       // header_size, version, width, height, bytes
constexpr std::size_t kGbrV2HeaderBytes = 28;       // + magic + spacing
constexpr std::size_t kGihMaxLineBytes = 1024;
constexpr std::size_t kGihMaxFrames = 4096;
constexpr int kDecimalBase = 10;

std::string NameFromHeader(BigEndianCursor& c, std::size_t name_bytes, uint32_t version) {
    std::string raw(name_bytes, '\0');
    c.Bytes(reinterpret_cast<uint8_t*>(raw.data()), name_bytes);
    if (version == kGbrVersion1) {
        return Latin1ToUtf8(raw);   // v1: codificação indefinida, lida como Latin-1 (como o Krita)
    }
    const std::size_t end = raw.find('\0');
    return end == std::string::npos ? raw : raw.substr(0, end);
}

// Um .gbr a partir da posição atual do cursor; o cursor termina logo depois dos pixels.
bool ReadOneGbr(BigEndianCursor& c, GbrBrush& brush, std::string& error) {
    uint32_t header_size = 0;
    uint32_t version = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t bytes = 0;
    if (!c.U32(header_size) || !c.U32(version) || !c.U32(width) || !c.U32(height) || !c.U32(bytes)) {
        error = TranslateUiText("Draw::UiText", "Arquivo de ponta truncado no cabeçalho.");
        return false;
    }
    std::size_t fixed = kGbrV1HeaderBytes;
    if (version == kGbrVersion2) {
        uint32_t magic = 0;
        uint32_t spacing = 0;
        if (!c.U32(magic) || !c.U32(spacing) || magic != kGbrMagic) {
            error = TranslateUiText("Draw::UiText", "Assinatura GIMP ausente: não é um .gbr.");
            return false;
        }
        if (spacing > static_cast<uint32_t>(kGbrMaxSpacingPercent)) {
            error = TranslateUiText("Draw::UiText", "Espaçamento acima de 1000%: arquivo corrompido.");
            return false;
        }
        brush.spacing_percent = static_cast<int>(spacing);
        fixed = kGbrV2HeaderBytes;
    } else if (version != kGbrVersion1) {
        error = TranslateUiText("Draw::UiText", "Versão de .gbr não suportada: ") + std::to_string(version) + ".";
        return false;
    }

    if (header_size < fixed || header_size - fixed > kGbrMaxNameBytes || header_size - fixed > c.Remaining()) {
        error = TranslateUiText("Draw::UiText", "Cabeçalho de .gbr com tamanho inválido.");
        return false;
    }
    brush.name = NameFromHeader(c, header_size - fixed, version);

    const bool known_depth = bytes == static_cast<uint32_t>(kGbrGrayBytes) ||
                             bytes == static_cast<uint32_t>(kGbrRgbaBytes);
    if (width < 1 || height < 1 || width > static_cast<uint32_t>(kGbrMaxDimensionPx) ||
        height > static_cast<uint32_t>(kGbrMaxDimensionPx) || !known_depth) {
        error = TranslateUiText("Draw::UiText", "Ponta .gbr com dimensões ou profundidade inválidas.");
        return false;
    }
    const std::size_t pixel_bytes = std::size_t{width} * height * bytes;
    if (pixel_bytes > c.Remaining()) {
        error = TranslateUiText("Draw::UiText", "Arquivo de ponta truncado nos pixels.");
        return false;
    }
    brush.width = static_cast<int>(width);
    brush.height = static_cast<int>(height);
    brush.bytes_per_pixel = static_cast<int>(bytes);
    brush.pixels.resize(pixel_bytes);
    return c.Bytes(brush.pixels.data(), pixel_bytes);
}

bool ReadLine(BigEndianCursor& c, std::string& out) {
    out.clear();
    uint8_t ch = 0;
    while (c.U8(ch)) {
        if (ch == '\n') return true;
        if (out.size() >= kGihMaxLineBytes) return false;
        out.push_back(static_cast<char>(ch));
    }
    return false;
}

} // namespace

GbrReadResult ReadGbr(const uint8_t* data, std::size_t size) {
    GbrReadResult r;
    BigEndianCursor c(data, data ? size : 0);
    GbrBrush brush;
    if (ReadOneGbr(c, brush, r.error)) {
        r.brushes.push_back(std::move(brush));
    }
    r.ok = !r.brushes.empty();
    return r;
}

// §3: linha 1 = nome, linha 2 = "<quadros> <parâmetros>", depois os .gbr em sequência.
GbrReadResult ReadGih(const uint8_t* data, std::size_t size) {
    GbrReadResult r;
    BigEndianCursor c(data, data ? size : 0);
    std::string count_line;
    if (!ReadLine(c, r.pipe_name) || !ReadLine(c, count_line)) {
        r.error = TranslateUiText("Draw::UiText", "Cabeçalho de .gih ilegível.");
        return r;
    }
    const long frames = std::strtol(count_line.c_str(), nullptr, kDecimalBase);
    if (frames < 1 || static_cast<std::size_t>(frames) > kGihMaxFrames) {
        r.error = TranslateUiText("Draw::UiText", "Número de quadros do .gih inválido.");
        return r;
    }
    // Arquivos reais declaram mais quadros do que trazem (fairy-dust.gih do Krita: "4", traz 1).
    // Acabar certinho na fronteira de um quadro é aviso; acabar no meio de um é erro.
    for (long i = 0; i < frames && c.Remaining() > 0; ++i) {
        GbrBrush brush;
        if (!ReadOneGbr(c, brush, r.error)) break;
        r.brushes.push_back(std::move(brush));
    }
    r.ok = !r.brushes.empty();
    if (r.ok && static_cast<long>(r.brushes.size()) < frames && r.error.empty()) {
        r.error = TranslateUiText("Draw::UiText", "O .gih declara ") + std::to_string(frames) + TranslateUiText("Draw::UiText", " quadro(s), mas traz ") +
                  std::to_string(r.brushes.size()) + ".";
    }
    if (!r.ok && r.error.empty()) {
        r.error = TranslateUiText("Draw::UiText", "O .gih não traz nenhum quadro.");
    }
    return r;
}

bool ReadBinaryFile(const std::string& path, std::size_t max_bytes, std::vector<uint8_t>& out,
                    std::string& error) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        error = TranslateUiText("Draw::UiText", "Não foi possível abrir o arquivo.");
        return false;
    }
    const std::streamoff length = file.tellg();
    if (length < 0 || static_cast<uint64_t>(length) > max_bytes) {
        error = TranslateUiText("Draw::UiText", "Arquivo maior que o limite de importação.");
        return false;
    }
    out.resize(static_cast<std::size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(out.data()), length)) {
        error = TranslateUiText("Draw::UiText", "Falha ao ler o arquivo.");
        return false;
    }
    return true;
}

} // namespace Draw
