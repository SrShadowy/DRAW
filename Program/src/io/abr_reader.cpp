#include "abr_reader.hpp"
#include "big_endian_cursor.hpp"
#include "gbr_reader.hpp"
#include "utf16_text.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <cstring>

namespace Draw {
namespace {

constexpr uint16_t kAbrVersion1 = 1;
constexpr uint16_t kAbrVersion2 = 2;
constexpr uint16_t kAbrVersion6 = 6;
constexpr uint16_t kAbrVersion10 = 10;
constexpr uint16_t kAbrSubversion1 = 1;
constexpr uint16_t kAbrSubversion2 = 2;
constexpr uint16_t kAbrComputedBrush = 1;
constexpr uint16_t kAbrSampledBrush = 2;

constexpr std::size_t kSampleKeyBytes = 37;          // u8 comprimento + UUID ASCII de 36
constexpr std::size_t kSubversion1PreambleBytes = 10;
constexpr std::size_t kSubversion2PreambleBytes = 264;
constexpr std::size_t kShortBoundsBytes = 8;         // 4 × i16, redundantes com os i32
constexpr std::size_t kSampleAlignment = 4;
constexpr std::size_t kFourCcBytes = 4;
constexpr const char* kSectionSignature = "8BIM";
constexpr const char* kSampleSectionKey = "samp";

constexpr uint8_t kRawData = 0;
constexpr uint8_t kPackBits = 1;
constexpr uint16_t kDepth8 = 8;
constexpr uint16_t kDepth16 = 16;
constexpr int kPackBitsNop = -128;
constexpr std::size_t kPackBitsMaxRun = 128;      // um par controle+valor produz no máximo isto
constexpr std::size_t kPackBitsMinPairBytes = 2;
constexpr int kSignedByteRange = 256;
constexpr int kSignedByteLimit = 128;

constexpr uint32_t kU16Max = 65535;
constexpr uint32_t kU8Max = 255;
constexpr uint32_t kMaxNameUnits = 1024;

// u32 unidades + UTF-16 BE com o NUL final incluído.
bool ReadUcs2Name(BigEndianCursor& c, std::string& out) {
    uint32_t units = 0;
    if (!c.U32(units) || units > kMaxNameUnits) return false;
    std::vector<uint16_t> text(units);
    for (uint16_t& unit : text) {
        if (!c.U16(unit)) return false;
    }
    out = Utf16ToUtf8(text);
    return true;
}

// Uma linha PackBits: precisa produzir exatamente `width` bytes consumindo todo `in`.
bool DecodePackBitsRow(BigEndianCursor in, uint8_t* row, std::size_t width) {
    std::size_t written = 0;
    while (in.Remaining() > 0) {
        uint8_t control_byte = 0;
        in.U8(control_byte);
        int n = control_byte;
        if (n >= kSignedByteLimit) {
            n -= kSignedByteRange;
        }
        if (n == kPackBitsNop) {
            continue;
        }
        if (n >= 0) {
            const std::size_t count = static_cast<std::size_t>(n) + 1;
            if (count > width - written || !in.Bytes(row + written, count)) return false;
            written += count;
        } else {
            const std::size_t count = static_cast<std::size_t>(1 - n);
            uint8_t value = 0;
            if (count > width - written || !in.U8(value)) return false;
            std::memset(row + written, value, count);
            written += count;
        }
    }
    return written == width;
}

bool DecodePackBits(BigEndianCursor& c, AbrTip& tip) {
    const auto width = static_cast<std::size_t>(tip.width);
    const auto height = static_cast<std::size_t>(tip.height);
    std::vector<uint16_t> row_bytes(height);
    for (uint16_t& len : row_bytes) {
        if (!c.U16(len)) return false;
    }
    for (std::size_t y = 0; y < height; ++y) {
        if (row_bytes[y] > c.Remaining()) return false;
        if (!DecodePackBitsRow(c.Window(row_bytes[y]), tip.mask.data() + y * width, width)) {
            return false;
        }
        c.Skip(row_bytes[y]);
    }
    return true;
}

bool DecodeRaw16(BigEndianCursor& c, AbrTip& tip) {
    // [não verificado] little-endian, como o GIMP (ver SPEC-005 §6).
    for (uint8_t& out : tip.mask) {
        uint8_t b[2];
        if (!c.Bytes(b, sizeof(b))) return false;
        const uint32_t value = uint32_t{b[0]} | (uint32_t{b[1]} << 8);
        out = static_cast<uint8_t>((value * kU8Max + kU16Max / 2) / kU16Max);
    }
    return true;
}

// Antes de alocar: os bytes que restam bastam para essa ponta? (arquivo minúsculo não aloca 64 MB)
bool FitsRemaining(std::size_t remaining, std::size_t width, std::size_t height, uint16_t depth,
                   uint8_t compression) {
    if (compression == kPackBits) {
        const std::size_t pairs_per_row = (width + kPackBitsMaxRun - 1) / kPackBitsMaxRun;
        const std::size_t min_row_bytes = sizeof(uint16_t) + pairs_per_row * kPackBitsMinPairBytes;
        return height * min_row_bytes <= remaining;
    }
    const std::size_t bytes_per_pixel = depth == kDepth16 ? sizeof(uint16_t) : 1;
    return width * height * bytes_per_pixel <= remaining;
}

// §6: bounds + depth + compressão + pixels.
bool ReadSample(BigEndianCursor& c, AbrTip& tip) {
    int32_t top = 0;
    int32_t left = 0;
    int32_t bottom = 0;
    int32_t right = 0;
    uint16_t depth = 0;
    uint8_t compression = 0;
    if (!c.I32(top) || !c.I32(left) || !c.I32(bottom) || !c.I32(right)) return false;
    if (!c.U16(depth) || !c.U8(compression)) return false;

    const int64_t width = int64_t{right} - left;
    const int64_t height = int64_t{bottom} - top;
    if (width < 1 || height < 1 || width > kAbrMaxTipDimensionPx || height > kAbrMaxTipDimensionPx) {
        return false;
    }
    const auto w = static_cast<std::size_t>(width);
    const auto h = static_cast<std::size_t>(height);
    if (!FitsRemaining(c.Remaining(), w, h, depth, compression)) return false;
    tip.width = static_cast<int>(width);
    tip.height = static_cast<int>(height);
    tip.mask.assign(w * h, 0);

    if (compression == kPackBits && depth == kDepth8) {
        return DecodePackBits(c, tip);
    }
    if (compression == kRawData && depth == kDepth8) {
        return c.Bytes(tip.mask.data(), tip.mask.size());
    }
    if (compression == kRawData && depth == kDepth16) {
        return DecodeRaw16(c, tip);
    }
    return false;
}

void AcceptTip(AbrReadResult& r, bool decoded, AbrTip&& tip) {
    if (decoded) {
        r.tips.push_back(std::move(tip));
    } else {
        ++r.skipped_invalid;
    }
}

bool ReadV12SampledBody(BigEndianCursor& c, uint16_t version, AbrTip& tip) {
    uint32_t misc = 0;
    uint16_t spacing = 0;
    uint8_t antialias = 0;
    if (!c.U32(misc) || !c.U16(spacing)) return false;
    if (version == kAbrVersion2 && !ReadUcs2Name(c, tip.name)) return false;
    if (!c.U8(antialias) || !c.Skip(kShortBoundsBytes)) return false;
    tip.spacing_percent = spacing == 0 ? kAbrNoSpacing : static_cast<int>(spacing);
    return ReadSample(c, tip);
}

// §4: `count` registros; o próximo sempre em início do corpo + size.
void ReadV12(BigEndianCursor& c, uint16_t version, uint16_t count, AbrReadResult& r) {
    for (uint16_t i = 0; i < count && r.tips.size() < kAbrMaxTips; ++i) {
        uint16_t type = 0;
        uint32_t size = 0;
        if (!c.U16(type) || !c.U32(size) || size > c.Remaining()) {
            r.error = TranslateUiText("Draw::UiText", "Arquivo .abr truncado no registro ") + std::to_string(i + 1) + ".";
            return;
        }
        BigEndianCursor body = c.Window(size);
        c.Skip(size);
        if (type == kAbrComputedBrush) {
            ++r.skipped_computed;
            continue;
        }
        if (type != kAbrSampledBrush) {
            ++r.skipped_invalid;
            continue;
        }
        AbrTip tip;
        const bool decoded = ReadV12SampledBody(body, version, tip);
        AcceptTip(r, decoded, std::move(tip));
    }
}

// Pula seções 8BIM até `key`; devolve o tamanho do corpo dela.
bool FindSection(BigEndianCursor& c, const char* key, uint32_t& out_size, std::string& error) {
    while (c.Remaining() > 0) {
        char signature[kFourCcBytes];
        char name[kFourCcBytes];
        uint32_t size = 0;
        if (!c.Bytes(reinterpret_cast<uint8_t*>(signature), kFourCcBytes) ||
            !c.Bytes(reinterpret_cast<uint8_t*>(name), kFourCcBytes) || !c.U32(size)) {
            error = TranslateUiText("Draw::UiText", "Arquivo .abr truncado no cabeçalho de seção.");
            return false;
        }
        if (std::memcmp(signature, kSectionSignature, kFourCcBytes) != 0) {
            error = TranslateUiText("Draw::UiText", "Seção sem assinatura 8BIM: arquivo .abr corrompido.");
            return false;
        }
        if (std::memcmp(name, key, kFourCcBytes) == 0) {
            out_size = size;
            return true;
        }
        if (!c.Skip(size)) {
            error = TranslateUiText("Draw::UiText", "Arquivo .abr truncado dentro de uma seção.");
            return false;
        }
    }
    error = TranslateUiText("Draw::UiText", "O arquivo .abr não tem seção de pontas amostradas (samp).");
    return false;
}

// §5: amostras alinhadas a 4 dentro da seção `samp`.
void ReadV6(BigEndianCursor& c, uint16_t subversion, AbrReadResult& r) {
    uint32_t section_size = 0;
    if (!FindSection(c, kSampleSectionKey, section_size, r.error)) return;
    if (section_size > c.Remaining()) {
        r.error = TranslateUiText("Draw::UiText", "Seção samp truncada: lidas só as pontas completas.");
        section_size = static_cast<uint32_t>(c.Remaining());
    }
    BigEndianCursor section = c.Window(section_size);
    const std::size_t preamble =
        subversion == kAbrSubversion1 ? kSubversion1PreambleBytes : kSubversion2PreambleBytes;
    uint32_t sample_size = 0;
    while (r.tips.size() < kAbrMaxTips && section.U32(sample_size)) {
        if (sample_size > section.Remaining()) {
            ++r.skipped_invalid;
            r.error = TranslateUiText("Draw::UiText", "Seção samp truncada: lidas só as pontas completas.");
            return;
        }
        BigEndianCursor sample = section.Window(sample_size);
        const std::size_t padded = (std::size_t{sample_size} + kSampleAlignment - 1) / kSampleAlignment *
                                   kSampleAlignment;
        section.Skip(std::min(padded, section.Remaining()));
        AbrTip tip;
        const bool decoded = sample.Skip(kSampleKeyBytes + preamble) && ReadSample(sample, tip);
        AcceptTip(r, decoded, std::move(tip));
    }
}

bool IsSupported(uint16_t version, uint16_t second) {
    if (version == kAbrVersion1 || version == kAbrVersion2) {
        return true;
    }
    const bool sectioned = version == kAbrVersion6 || version == kAbrVersion10;
    return sectioned && (second == kAbrSubversion1 || second == kAbrSubversion2);
}

} // namespace

AbrReadResult ReadAbr(const uint8_t* data, std::size_t size) {
    AbrReadResult r;
    BigEndianCursor c(data, data ? size : 0);
    uint16_t second = 0;
    if (!c.U16(r.version) || !c.U16(second)) {
        r.error = TranslateUiText("Draw::UiText", "Arquivo .abr vazio ou truncado no cabeçalho.");
        return r;
    }
    if (!IsSupported(r.version, second)) {
        r.error = TranslateUiText("Draw::UiText", "Versão de .abr não suportada: ") + std::to_string(r.version) + TranslateUiText("Draw::UiText", " (subversão ") +
                  std::to_string(second) + ").";
        return r;
    }
    if (r.version == kAbrVersion1 || r.version == kAbrVersion2) {
        ReadV12(c, r.version, second, r);
    } else {
        r.subversion = second;
        ReadV6(c, second, r);
    }
    r.ok = !r.tips.empty();
    if (!r.ok && r.error.empty()) {
        r.error = r.skipped_computed > 0
                      ? TranslateUiText("Draw::UiText", "O arquivo só tem pincéis computados, que não têm ponta para importar.")
                      : TranslateUiText("Draw::UiText", "Nenhuma ponta válida no arquivo .abr.");
    }
    return r;
}

AbrReadResult ReadAbrFile(const std::string& path) {
    std::vector<uint8_t> bytes;
    AbrReadResult r;
    if (!ReadBinaryFile(path, kAbrMaxFileBytes, bytes, r.error)) {
        return r;
    }
    return ReadAbr(bytes.data(), bytes.size());
}

} // namespace Draw
