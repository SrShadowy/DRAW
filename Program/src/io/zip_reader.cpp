#include "zip_reader.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <zlib.h>
#include <algorithm>

namespace Draw {
namespace {

constexpr uint32_t kEndOfCentralDirSignature = 0x06054b50;
constexpr uint32_t kCentralHeaderSignature = 0x02014b50;
constexpr uint32_t kLocalHeaderSignature = 0x04034b50;
constexpr std::size_t kEndOfCentralDirBytes = 22;
constexpr std::size_t kCentralHeaderBytes = 46;
constexpr std::size_t kLocalHeaderBytes = 30;
constexpr std::size_t kMaxCommentBytes = 65535;
constexpr uint16_t kZip64Count = 0xFFFF;
constexpr uint32_t kZip64Size = 0xFFFFFFFF;
constexpr uint16_t kEncryptedFlag = 0x0001;
constexpr uint16_t kMethodStored = 0;
constexpr uint16_t kMethodDeflate = 8;

// Offsets dos campos (APPNOTE da PKWARE: cabeçalho local, cabeçalho central e fim do diretório).
constexpr std::size_t kEocdEntryCount = 10;
constexpr std::size_t kEocdDirSize = 12;
constexpr std::size_t kEocdDirOffset = 16;
constexpr std::size_t kCentralFlags = 8;
constexpr std::size_t kCentralMethod = 10;
constexpr std::size_t kCentralCrc = 16;
constexpr std::size_t kCentralCompressed = 20;
constexpr std::size_t kCentralUncompressed = 24;
constexpr std::size_t kCentralNameLength = 28;
constexpr std::size_t kCentralExtraLength = 30;
constexpr std::size_t kCentralCommentLength = 32;
constexpr std::size_t kCentralLocalOffset = 42;
constexpr std::size_t kLocalNameLength = 26;
constexpr std::size_t kLocalExtraLength = 28;

uint16_t Le16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t Le32(const uint8_t* p) {
    return uint32_t{p[0]} | (uint32_t{p[1]} << 8) | (uint32_t{p[2]} << 16) | (uint32_t{p[3]} << 24);
}

// O fim do diretório central fica nos últimos 22 bytes + comentário (até 64 KiB).
bool FindEndOfCentralDir(const std::vector<uint8_t>& bytes, std::size_t& out_pos) {
    if (bytes.size() < kEndOfCentralDirBytes) return false;
    const std::size_t last = bytes.size() - kEndOfCentralDirBytes;
    const std::size_t first = last > kMaxCommentBytes ? last - kMaxCommentBytes : 0;
    for (std::size_t pos = last + 1; pos-- > first;) {
        if (Le32(bytes.data() + pos) == kEndOfCentralDirSignature) {
            out_pos = pos;
            return true;
        }
    }
    return false;
}

bool Inflate(const uint8_t* src, std::size_t src_size, std::vector<uint8_t>& out) {
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return false;
    zs.next_in = const_cast<Bytef*>(src);
    zs.avail_in = static_cast<uInt>(src_size);
    zs.next_out = out.data();
    zs.avail_out = static_cast<uInt>(out.size());
    const int status = inflate(&zs, Z_FINISH);
    const bool exact = status == Z_STREAM_END && zs.total_out == out.size();
    inflateEnd(&zs);
    return exact;   // tamanho declarado é teto: mais saída que isso (bomba) para aqui
}

} // namespace

bool ZipArchive::Load(std::vector<uint8_t> bytes, std::string& error) {
    bytes_ = std::move(bytes);
    entries_.clear();
    std::size_t eocd = 0;
    if (!FindEndOfCentralDir(bytes_, eocd)) {
        error = TranslateUiText("Draw::UiText", "Não é um arquivo zip (fim do diretório central ausente).");
        return false;
    }
    const uint8_t* e = bytes_.data() + eocd;
    const uint16_t count = Le16(e + kEocdEntryCount);
    const uint32_t dir_size = Le32(e + kEocdDirSize);
    const uint32_t dir_offset = Le32(e + kEocdDirOffset);
    if (count == kZip64Count || dir_offset == kZip64Size) {
        error = TranslateUiText("Draw::UiText", "Zip64 não é suportado.");
        return false;
    }
    if (count > kZipMaxEntries || std::size_t{dir_offset} + dir_size > eocd) {
        error = TranslateUiText("Draw::UiText", "Diretório central do zip inválido.");
        return false;
    }
    std::size_t pos = dir_offset;
    const std::size_t dir_end = std::size_t{dir_offset} + dir_size;
    for (uint16_t i = 0; i < count; ++i) {
        if (pos + kCentralHeaderBytes > dir_end || Le32(bytes_.data() + pos) != kCentralHeaderSignature) {
            error = TranslateUiText("Draw::UiText", "Entrada do diretório central do zip corrompida.");
            return false;
        }
        const uint8_t* h = bytes_.data() + pos;
        const std::size_t name_len = Le16(h + kCentralNameLength);
        const std::size_t record = kCentralHeaderBytes + name_len + Le16(h + kCentralExtraLength) +
                                   Le16(h + kCentralCommentLength);
        if (pos + record > dir_end) {
            error = TranslateUiText("Draw::UiText", "Entrada do diretório central do zip truncada.");
            return false;
        }
        ZipEntry entry;
        entry.name.assign(reinterpret_cast<const char*>(h + kCentralHeaderBytes), name_len);
        entry.method = Le16(h + kCentralMethod);
        entry.crc32 = Le32(h + kCentralCrc);
        entry.compressed_size = Le32(h + kCentralCompressed);
        entry.uncompressed_size = Le32(h + kCentralUncompressed);
        entry.local_header_offset = Le32(h + kCentralLocalOffset);
        entry.encrypted = (Le16(h + kCentralFlags) & kEncryptedFlag) != 0;
        entries_.push_back(std::move(entry));
        pos += record;
    }
    return true;
}

const ZipEntry* ZipArchive::Find(const std::string& name) const noexcept {
    for (const ZipEntry& entry : entries_) {
        if (entry.name == name) return &entry;
    }
    return nullptr;
}

bool ZipArchive::Extract(const ZipEntry& entry, std::vector<uint8_t>& out, std::string& error) const {
    if (entry.encrypted || (entry.method != kMethodStored && entry.method != kMethodDeflate)) {
        error = TranslateUiText("Draw::UiText", "Entrada \"") + entry.name + TranslateUiText("Draw::UiText", "\" criptografada ou com compressão não suportada.");
        return false;
    }
    if (entry.uncompressed_size > kZipMaxEntryBytes || entry.compressed_size == kZip64Size) {
        error = TranslateUiText("Draw::UiText", "Entrada \"") + entry.name + TranslateUiText("Draw::UiText", "\" grande demais.");
        return false;
    }
    const std::size_t local = entry.local_header_offset;
    if (local + kLocalHeaderBytes > bytes_.size() || Le32(bytes_.data() + local) != kLocalHeaderSignature) {
        error = TranslateUiText("Draw::UiText", "Cabeçalho local de \"") + entry.name + TranslateUiText("Draw::UiText", "\" corrompido.");
        return false;
    }
    const uint8_t* h = bytes_.data() + local;
    const std::size_t data_start =
        local + kLocalHeaderBytes + Le16(h + kLocalNameLength) + Le16(h + kLocalExtraLength);
    if (data_start > bytes_.size() || entry.compressed_size > bytes_.size() - data_start) {
        error = TranslateUiText("Draw::UiText", "Dados de \"") + entry.name + TranslateUiText("Draw::UiText", "\" truncados.");
        return false;
    }
    const uint8_t* data = bytes_.data() + data_start;
    out.assign(entry.uncompressed_size, 0);
    bool decoded = false;
    if (entry.method == kMethodStored) {
        decoded = entry.compressed_size == entry.uncompressed_size;
        if (decoded) {
            std::copy(data, data + entry.compressed_size, out.begin());
        }
    } else {
        decoded = out.empty() || Inflate(data, entry.compressed_size, out);
    }
    const auto crc = static_cast<uint32_t>(crc32(0L, out.data(), static_cast<uInt>(out.size())));
    if (!decoded || crc != entry.crc32) {
        error = TranslateUiText("Draw::UiText", "Dados de \"") + entry.name + TranslateUiText("Draw::UiText", "\" corrompidos (CRC ou compressão).");
        out.clear();
        return false;
    }
    return true;
}

} // namespace Draw
