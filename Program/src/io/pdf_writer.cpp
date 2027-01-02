#include "pdf_writer.hpp"
#include "utf16_text.hpp"

#include <array>
#include <charconv>
#include <cstdlib>
#include <ostream>
#include <zlib.h>

namespace Draw {

namespace {

constexpr int kCatalogObject = 1;
constexpr int kPagesObject = 2;
constexpr int kFixedObjects = 2;
constexpr int kDecimals = 3;
constexpr size_t kRgbaChannels = 4;
constexpr size_t kRgbChannels = 3;
constexpr uint32_t kOpaque = 255;
constexpr uint32_t kHalfOpaque = kOpaque / 2;
constexpr size_t kDeflateBufferBytes = 256 * 1024;
// Lugar de cada objeto na tabela: exatamente dez algarismos.
constexpr size_t kOffsetDigits = 10;
constexpr uint64_t kMaxOffset = 9'999'999'999;

// Filtros de linha do PNG, que o PDF também entende (Predictor 15): a linha vira diferenças e comprime mais.
enum RowFilter : uint8_t { kFilterNone = 0, kFilterSub = 1, kFilterUp = 2 };
constexpr std::array<RowFilter, 3> kRowFilters = {kFilterNone, kFilterSub, kFilterUp};

// Número com ponto decimal em qualquer idioma do sistema (printf usaria a vírgula do português).
std::string Number(double value) {
    std::array<char, 64> text{};
    const auto end = std::to_chars(text.data(), text.data() + text.size(), value, std::chars_format::fixed, kDecimals);
    return std::string(text.data(), end.ptr);
}

std::string Reference(int object) {
    return std::to_string(object) + " 0 R";
}

// Texto do PDF em UTF-16 e hexadecimal: nenhum caractere precisa de escape.
std::string HexText(const std::string& utf8) {
    constexpr char kHex[] = "0123456789ABCDEF";
    constexpr int kNibblesPerUnit = 4;
    constexpr int kBitsPerNibble = 4;
    constexpr int kNibbleMask = 0xF;
    std::string text = "<FEFF";
    for (const uint16_t unit : Utf8ToUtf16(utf8)) {
        for (int nibble = kNibblesPerUnit - 1; nibble >= 0; --nibble) {
            text += kHex[(unit >> (nibble * kBitsPerNibble)) & kNibbleMask];
        }
    }
    return text + ">";
}

// Uma linha RGBA (alfa reto) em RGB sobre branco.
void ToRgbRow(const uint8_t* rgba, size_t pixels, uint8_t* rgb) {
    for (size_t i = 0; i < pixels; ++i) {
        const uint8_t* src = rgba + i * kRgbaChannels;
        const uint32_t alpha = src[kRgbChannels];
        for (size_t c = 0; c < kRgbChannels; ++c) {
            const uint32_t over_white = src[c] * alpha + kOpaque * (kOpaque - alpha);
            rgb[i * kRgbChannels + c] = static_cast<uint8_t>((over_white + kHalfOpaque) / kOpaque);
        }
    }
}

// Filtra `row` em `out` (o primeiro byte diz o filtro) e devolve o peso: menor costuma comprimir mais.
uint64_t FilterRow(RowFilter filter, const std::vector<uint8_t>& row, const std::vector<uint8_t>& above,
                   std::vector<uint8_t>& out) {
    out[0] = filter;
    uint64_t weight = 0;
    for (size_t i = 0; i < row.size(); ++i) {
        uint8_t predicted = 0;
        if (filter == kFilterUp) {
            predicted = above[i];
        } else if (filter == kFilterSub && i >= kRgbChannels) {
            predicted = row[i - kRgbChannels];
        }
        const auto delta = static_cast<uint8_t>(row[i] - predicted);
        out[i + 1] = delta;
        weight += static_cast<uint64_t>(std::abs(static_cast<int>(static_cast<int8_t>(delta))));
    }
    return weight;
}

// zlib para um fluxo, por partes: a imagem comprimida não fica inteira na memória.
class DeflateStream {
public:
    explicit DeflateStream(std::ostream& out)
        : out_(out), buffer_(kDeflateBufferBytes), ready_(deflateInit(&stream_, Z_DEFAULT_COMPRESSION) == Z_OK) {}
    ~DeflateStream() {
        if (ready_) {
            deflateEnd(&stream_);
        }
    }
    DeflateStream(const DeflateStream&) = delete;
    DeflateStream& operator=(const DeflateStream&) = delete;

    bool Write(std::vector<uint8_t>& bytes) { return Run(bytes.data(), bytes.size(), Z_NO_FLUSH); }
    bool Finish() { return Run(nullptr, 0, Z_FINISH); }
    [[nodiscard]] uint64_t Bytes() const noexcept { return bytes_; }

private:
    bool Run(uint8_t* data, size_t size, int flush) {
        if (!ready_) {
            return false;
        }
        stream_.next_in = data;
        stream_.avail_in = static_cast<uInt>(size);
        int result = Z_OK;
        do {
            stream_.next_out = buffer_.data();
            stream_.avail_out = static_cast<uInt>(buffer_.size());
            result = deflate(&stream_, flush);
            if (result == Z_STREAM_ERROR) {
                return false;
            }
            const size_t made = buffer_.size() - stream_.avail_out;
            out_.write(reinterpret_cast<const char*>(buffer_.data()), static_cast<std::streamsize>(made));
            bytes_ += made;
        } while (stream_.avail_out == 0);
        return out_.good() && (flush != Z_FINISH || result == Z_STREAM_END);
    }

    std::ostream& out_;
    std::vector<uint8_t> buffer_;
    z_stream stream_{};
    bool ready_ = false;
    uint64_t bytes_ = 0;
};

} // namespace

PdfWriter::PdfWriter(std::ostream& out) : out_(out), offsets_(kFixedObjects, 0) {
    // A versão é a primeira que tem UserUnit. A segunda linha avisa a quem transfere o arquivo que ele é binário.
    Text("%PDF-1.6\n%\xE2\xE3\xCF\xD3\n");
}

int PdfWriter::NewObject() {
    offsets_.push_back(0);
    return static_cast<int>(offsets_.size());
}

void PdfWriter::BeginObject(int number) {
    offsets_[static_cast<size_t>(number) - 1] = static_cast<uint64_t>(out_.tellp());
    Text(std::to_string(number) + " 0 obj\n");
}

void PdfWriter::EndObject() {
    Text("\nendobj\n");
}

void PdfWriter::Text(std::string_view text) {
    out_.write(text.data(), static_cast<std::streamsize>(text.size()));
}

bool PdfWriter::WritePixels(const RasterImageBuffer& image, const std::atomic<bool>* cancel, uint64_t& bytes) {
    const auto width = static_cast<size_t>(image.width);
    const size_t row_bytes = width * kRgbChannels;
    std::vector<uint8_t> row(row_bytes);
    std::vector<uint8_t> above(row_bytes, 0);
    std::vector<uint8_t> candidate(row_bytes + 1);
    std::vector<uint8_t> best(row_bytes + 1);
    DeflateStream deflater(out_);
    for (int32_t y = 0; y < image.height; ++y) {
        if (cancel && *cancel) {
            return false;
        }
        ToRgbRow(image.rgba8888.data() + static_cast<size_t>(y) * width * kRgbaChannels, width, row.data());
        uint64_t lightest = UINT64_MAX;
        for (const RowFilter filter : kRowFilters) {
            const uint64_t weight = FilterRow(filter, row, above, candidate);
            if (weight < lightest) {
                lightest = weight;
                best.swap(candidate);
            }
        }
        if (!deflater.Write(best)) {
            return false;
        }
        row.swap(above);
    }
    const bool finished = deflater.Finish();
    bytes = deflater.Bytes();
    return finished;
}

bool PdfWriter::AddImagePage(const RasterImageBuffer& image, const PdfPageLayout& layout,
                             const std::atomic<bool>* cancel) {
    if (image.width <= 0 || image.height <= 0 ||
        image.rgba8888.size() != static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * kRgbaChannels) {
        return false;
    }
    const int page = NewObject();
    const int contents = NewObject();
    const int picture = NewObject();
    const int picture_bytes = NewObject();
    pages_.push_back(page);

    BeginObject(page);
    Text("<< /Type /Page /Parent " + Reference(kPagesObject) + " /MediaBox [0 0 " + Number(layout.page_width) + " " +
         Number(layout.page_height) + "]");
    if (layout.user_unit > 1) {
        Text(" /UserUnit " + std::to_string(layout.user_unit));
    }
    Text(" /Resources << /XObject << /Im0 " + Reference(picture) + " >> >> /Contents " + Reference(contents) + " >>");
    EndObject();

    const std::string drawing = "q " + Number(layout.width) + " 0 0 " + Number(layout.height) + " " + Number(layout.x) +
                                " " + Number(layout.y) + " cm /Im0 Do Q";
    BeginObject(contents);
    Text("<< /Length " + std::to_string(drawing.size()) + " >>\nstream\n" + drawing + "\nendstream");
    EndObject();

    BeginObject(picture);
    const std::string columns = std::to_string(image.width);
    Text("<< /Type /XObject /Subtype /Image /Width " + columns + " /Height " + std::to_string(image.height) +
         " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode /DecodeParms << /Predictor 15 /Colors 3 "
         "/BitsPerComponent 8 /Columns " + columns + " >> /Length " + Reference(picture_bytes) + " >>\nstream\n");
    uint64_t bytes = 0;
    if (!WritePixels(image, cancel, bytes)) {
        return false;
    }
    Text("\nendstream");
    EndObject();

    BeginObject(picture_bytes);   // só se sabe depois de comprimir
    Text(std::to_string(bytes));
    EndObject();
    return out_.good();
}

bool PdfWriter::Finish(const std::string& title) {
    if (pages_.empty()) {
        return false;
    }
    const int info = NewObject();
    BeginObject(info);
    Text("<< /Title " + HexText(title) + " /Producer (DRAW) >>");
    EndObject();

    BeginObject(kCatalogObject);
    Text("<< /Type /Catalog /Pages " + Reference(kPagesObject) + " /ViewerPreferences << /DisplayDocTitle true >> >>");
    EndObject();

    BeginObject(kPagesObject);
    Text("<< /Type /Pages /Count " + std::to_string(pages_.size()) + " /Kids [");
    for (const int page : pages_) {
        Text(Reference(page) + " ");
    }
    Text("] >>");
    EndObject();

    const auto table_at = static_cast<uint64_t>(out_.tellp());
    const std::string count = std::to_string(offsets_.size() + 1);
    Text("xref\n0 " + count + "\n0000000000 65535 f \n");
    for (const uint64_t offset : offsets_) {
        if (offset > kMaxOffset) {
            return false;
        }
        std::string digits = std::to_string(offset);
        digits.insert(0, kOffsetDigits - digits.size(), '0');
        Text(digits + " 00000 n \n");
    }
    Text("trailer\n<< /Size " + count + " /Root " + Reference(kCatalogObject) + " /Info " + Reference(info) +
         " >>\nstartxref\n" + std::to_string(table_at) + "\n%%EOF\n");
    return out_.good();
}

} // namespace Draw
