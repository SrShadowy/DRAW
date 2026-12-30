#include "user_settings_guides_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>
#include <vector>

namespace Draw {

namespace {

// v1 congelado: cabeçalho e, em seguida, `count` registros. O CRC cobre os campos depois da versão e os
// registros.
struct GuidesHeaderV1 {
    char magic[8]{};
    uint32_t version = kSheetGuidesChunkVersion;
    uint32_t crc32 = 0;
    uint8_t rulers = 0;
    uint8_t visible = 1;
    uint8_t snap = 1;
    uint8_t pad = 0;
    uint32_t count = 0;
};

struct TemplateRecordV1 {
    char name[kMaxMarginTemplateNameBytes + 4]{};   // termina em zero
    uint32_t unit = 0;
    uint32_t pad = 0;
    double top = 0;
    double bottom = 0;
    double left = 0;
    double right = 0;
    double bleed = 0;
};

static_assert(std::is_trivially_copyable_v<GuidesHeaderV1> && std::is_trivially_copyable_v<TemplateRecordV1>);

constexpr size_t kCrcOffset = offsetof(GuidesHeaderV1, rulers);

uint32_t ChunkCrc(const GuidesHeaderV1& header, const std::vector<TemplateRecordV1>& records) {
    uint32_t crc = UpdateCrc32(reinterpret_cast<const uint8_t*>(&header) + kCrcOffset, sizeof(header) - kCrcOffset);
    if (!records.empty()) {
        crc = UpdateCrc32(records.data(), records.size() * sizeof(TemplateRecordV1), crc);
    }
    return ~crc;
}

} // namespace

void UserSettingsGuidesIO::Sanitize(SheetGuideSettings& settings) {
    std::vector<MarginTemplate> kept;
    for (MarginTemplate& entry : settings.templates) {
        const bool repeated = std::any_of(kept.begin(), kept.end(),
                                          [&entry](const MarginTemplate& other) { return other.name == entry.name; });
        if (!entry.name.empty() && entry.name.size() <= kMaxMarginTemplateNameBytes && entry.margins.Valid() &&
            !repeated && kept.size() < kMaxMarginTemplates) {
            kept.push_back(std::move(entry));
        }
    }
    settings.templates = std::move(kept);
}

void UserSettingsGuidesIO::Write(std::ostream& out, const SheetGuideSettings& settings) {
    if (settings == SheetGuideSettings{}) {
        return;
    }
    std::vector<TemplateRecordV1> records;
    for (const MarginTemplate& entry : settings.templates) {
        TemplateRecordV1 record{};
        std::memcpy(record.name, entry.name.data(), std::min(entry.name.size(), kMaxMarginTemplateNameBytes));
        record.unit = static_cast<uint32_t>(entry.margins.unit);
        record.top = entry.margins.top;
        record.bottom = entry.margins.bottom;
        record.left = entry.margins.left;
        record.right = entry.margins.right;
        record.bleed = entry.margins.bleed;
        records.push_back(record);
    }
    GuidesHeaderV1 header{};
    std::memcpy(header.magic, kSheetGuidesChunkMagic, sizeof(kSheetGuidesChunkMagic));
    header.rulers = settings.rulers ? 1 : 0;
    header.visible = settings.visible ? 1 : 0;
    header.snap = settings.snap ? 1 : 0;
    header.count = static_cast<uint32_t>(records.size());
    header.crc32 = ChunkCrc(header, records);
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    out.write(reinterpret_cast<const char*>(records.data()),
              static_cast<std::streamsize>(records.size() * sizeof(TemplateRecordV1)));
}

size_t UserSettingsGuidesIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(GuidesHeaderV1) ||
        std::memcmp(data, kSheetGuidesChunkMagic, sizeof(kSheetGuidesChunkMagic)) != 0) {
        return 0;
    }
    GuidesHeaderV1 header{};
    std::memcpy(&header, data, sizeof(header));
    if (header.count > kMaxMarginTemplates) {
        return 0;
    }
    const size_t bytes = sizeof(header) + header.count * sizeof(TemplateRecordV1);
    return bytes <= size ? bytes : 0;
}

bool UserSettingsGuidesIO::Read(const uint8_t* data, size_t size, SheetGuideSettings& out) {
    if (ChunkBytes(data, size) == 0) {
        return false;
    }
    GuidesHeaderV1 header{};
    std::memcpy(&header, data, sizeof(header));
    std::vector<TemplateRecordV1> records(header.count);
    if (!records.empty()) {
        std::memcpy(records.data(), data + sizeof(header), records.size() * sizeof(TemplateRecordV1));
    }
    if (header.version != kSheetGuidesChunkVersion || header.crc32 != ChunkCrc(header, records)) {
        return false;
    }
    SheetGuideSettings read;
    read.rulers = header.rulers != 0;
    read.visible = header.visible != 0;
    read.snap = header.snap != 0;
    for (const TemplateRecordV1& record : records) {
        if (record.name[sizeof(record.name) - 1] != 0 || record.unit >= kMarginUnitCount) {
            return false;
        }
        read.templates.push_back({record.name, SheetMargins{static_cast<MarginUnit>(record.unit), record.top,
                                                            record.bottom, record.left, record.right, record.bleed}});
    }
    Sanitize(read);
    out = std::move(read);
    return true;
}

} // namespace Draw
