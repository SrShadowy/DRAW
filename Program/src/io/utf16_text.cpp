#include "utf16_text.hpp"

namespace Draw {
namespace {

// Codificação UTF-8 (RFC 3629): byte inicial por faixa + 6 bits por byte de continuação.
constexpr char32_t kUtf8OneByteEnd = 0x80;
constexpr char32_t kUtf8TwoByteEnd = 0x800;
constexpr char32_t kUtf8ThreeByteEnd = 0x10000;
constexpr char32_t kUtf8TwoByteLead = 0xC0;
constexpr char32_t kUtf8ThreeByteLead = 0xE0;
constexpr char32_t kUtf8FourByteLead = 0xF0;
constexpr char32_t kUtf8Continuation = 0x80;
constexpr char32_t kUtf8PayloadMask = 0x3F;
constexpr int kUtf8PayloadBits = 6;
constexpr char32_t kReplacementChar = 0xFFFD;

char Utf8Continuation(char32_t cp, int shift) {
    return static_cast<char>(kUtf8Continuation | ((cp >> shift) & kUtf8PayloadMask));
}

void AppendUtf8(std::string& out, char32_t cp) {
    if (cp < kUtf8OneByteEnd) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < kUtf8TwoByteEnd) {
        out.push_back(static_cast<char>(kUtf8TwoByteLead | (cp >> kUtf8PayloadBits)));
        out.push_back(Utf8Continuation(cp, 0));
    } else if (cp < kUtf8ThreeByteEnd) {
        out.push_back(static_cast<char>(kUtf8ThreeByteLead | (cp >> (2 * kUtf8PayloadBits))));
        out.push_back(Utf8Continuation(cp, kUtf8PayloadBits));
        out.push_back(Utf8Continuation(cp, 0));
    } else {
        out.push_back(static_cast<char>(kUtf8FourByteLead | (cp >> (3 * kUtf8PayloadBits))));
        out.push_back(Utf8Continuation(cp, 2 * kUtf8PayloadBits));
        out.push_back(Utf8Continuation(cp, kUtf8PayloadBits));
        out.push_back(Utf8Continuation(cp, 0));
    }
}

constexpr char32_t kHighSurrogateFirst = 0xD800;
constexpr char32_t kLowSurrogateFirst = 0xDC00;
constexpr char32_t kSurrogateEnd = 0xE000;
constexpr char32_t kSupplementaryBase = 0x10000;
constexpr int kSurrogateShift = 10;

bool IsHighSurrogate(char32_t unit) {
    return unit >= kHighSurrogateFirst && unit < kLowSurrogateFirst;
}

bool IsLowSurrogate(char32_t unit) {
    return unit >= kLowSurrogateFirst && unit < kSurrogateEnd;
}

} // namespace

std::string Utf16ToUtf8(const std::vector<uint16_t>& units) {
    std::string out;
    for (std::size_t i = 0; i < units.size() && units[i] != 0; ++i) {
        const char32_t unit = units[i];
        const bool paired = IsHighSurrogate(unit) && i + 1 < units.size() && IsLowSurrogate(units[i + 1]);
        if (paired) {
            const char32_t hi = unit - kHighSurrogateFirst;
            const char32_t lo = char32_t{units[i + 1]} - kLowSurrogateFirst;
            AppendUtf8(out, kSupplementaryBase + ((hi << kSurrogateShift) | lo));
            ++i;
        } else if (IsHighSurrogate(unit) || IsLowSurrogate(unit)) {
            AppendUtf8(out, kReplacementChar);
        } else {
            AppendUtf8(out, unit);
        }
    }
    return out;
}

namespace {

constexpr unsigned char kUtf8TwoByteLeadMask = 0xE0;
constexpr unsigned char kUtf8ThreeByteLeadMask = 0xF0;
constexpr unsigned char kUtf8FourByteLeadMask = 0xF8;
constexpr unsigned char kUtf8ContinuationMask = 0xC0;
constexpr char32_t kTwoBytePayload = 0x1F;
constexpr char32_t kThreeBytePayload = 0x0F;
constexpr char32_t kFourBytePayload = 0x07;
constexpr char32_t kMaxCodePoint = 0x10FFFF;
constexpr char32_t kTenBitMask = 0x3FF;

// Quantos bytes a sequência UTF-8 tem pelo byte inicial (0 = byte inicial inválido) e os bits dele.
int Utf8SequenceLength(unsigned char lead, char32_t& payload) {
    if (lead < kUtf8OneByteEnd) {
        payload = lead;
        return 1;
    }
    if ((lead & kUtf8TwoByteLeadMask) == kUtf8TwoByteLead) {
        payload = lead & kTwoBytePayload;
        return 2;
    }
    if ((lead & kUtf8ThreeByteLeadMask) == kUtf8ThreeByteLead) {
        payload = lead & kThreeBytePayload;
        return 3;
    }
    if ((lead & kUtf8FourByteLeadMask) == kUtf8FourByteLead) {
        payload = lead & kFourBytePayload;
        return 4;
    }
    return 0;
}

// O menor ponto de código que precisa de `length` bytes (abaixo disso é codificação longa demais).
char32_t MinCodePointFor(int length) {
    if (length == 2) return kUtf8OneByteEnd;
    if (length == 3) return kUtf8TwoByteEnd;
    if (length == 4) return kUtf8ThreeByteEnd;
    return 0;
}

void AppendUtf16(std::vector<uint16_t>& out, char32_t cp) {
    if (cp < kSupplementaryBase) {
        out.push_back(static_cast<uint16_t>(cp));
        return;
    }
    const char32_t offset = cp - kSupplementaryBase;
    out.push_back(static_cast<uint16_t>(kHighSurrogateFirst + (offset >> kSurrogateShift)));
    out.push_back(static_cast<uint16_t>(kLowSurrogateFirst + (offset & kTenBitMask)));
}

} // namespace

std::vector<uint16_t> Utf8ToUtf16(const std::string& text) {
    std::vector<uint16_t> out;
    size_t i = 0;
    while (i < text.size()) {
        char32_t cp = 0;
        const int length = Utf8SequenceLength(static_cast<unsigned char>(text[i]), cp);
        bool valid = length > 0 && i + static_cast<size_t>(length) <= text.size();
        for (int k = 1; valid && k < length; ++k) {
            const auto byte = static_cast<unsigned char>(text[i + static_cast<size_t>(k)]);
            valid = (byte & kUtf8ContinuationMask) == kUtf8Continuation;
            cp = (cp << kUtf8PayloadBits) | (byte & kUtf8PayloadMask);
        }
        const bool surrogate = cp >= kHighSurrogateFirst && cp < kSurrogateEnd;
        if (!valid || cp < MinCodePointFor(length) || cp > kMaxCodePoint || surrogate) {
            AppendUtf16(out, kReplacementChar);
            ++i;   // recomeça no byte seguinte
            continue;
        }
        AppendUtf16(out, cp);
        i += static_cast<size_t>(length);
    }
    return out;
}

std::string Latin1ToUtf8(const std::string& bytes) {
    std::string out;
    for (const char byte : bytes) {
        if (byte == '\0') break;
        AppendUtf8(out, static_cast<unsigned char>(byte));
    }
    return out;
}

} // namespace Draw
