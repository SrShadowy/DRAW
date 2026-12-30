#include "brush_state_store.hpp"
#include "../brush/brush_param_catalog.hpp"
#include "atomic_file.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>

namespace Draw {

namespace {

[[nodiscard]] uint32_t HeaderCrc(const BrushStateHeader& h) noexcept {
    return ComputeCrc32(&h, offsetof(BrushStateHeader, header_crc32));
}

[[nodiscard]] uint32_t RecordCrc(const BrushStateRecord& r) noexcept {
    return ComputeCrc32(&r, offsetof(BrushStateRecord, crc32));
}

// `reserved` guarda o dedo: bits 0..7 espaço de mistura, bit 8 "campos presentes", bits 16..23
// tinta própria em %. Registros antigos têm 0 e mantêm o que o preset trouxe.
constexpr uint32_t kSmudgeFieldsPresent = 1u << 8;
constexpr uint32_t kSmudgePaintShift = 16;
constexpr uint32_t kByteMask = 0xFFu;
constexpr double kPercent = 100.0;
// Em `stabilizer_flags`. Registro antigo tem 0: desligado, como era.
constexpr uint32_t kStayInAreaFlag = 1u << 17;
constexpr uint32_t kAreaGapShift = 18;
constexpr uint32_t kAreaGapMask = 0x3Fu;
static_assert(kMaxAreaGapPx <= static_cast<int>(kAreaGapMask), "O vão não cabe nos bits reservados a ele");

// O registro guarda float; o valor volta como double preso à faixa do parâmetro.
[[nodiscard]] double ClampParam(BrushParamId pid, float stored) noexcept {
    return BrushParam(pid).Clamp(static_cast<double>(stored));
}

} // namespace

BrushStateRecord BrushStateStore::FromBrushParams(uint64_t key_hash, const BrushParams& p) noexcept {
    BrushStateRecord r{};
    r.key_hash = key_hash;
    r.mode = static_cast<uint32_t>(p.mode);
    r.stabilizer_flags = static_cast<uint32_t>(static_cast<uint16_t>(p.stabilizer)) |
                         (p.follow_direction ? (1u << 16) : 0u) | (p.stay_in_area ? kStayInAreaFlag : 0u) |
                         (static_cast<uint32_t>(std::clamp(p.area_gap_px, 0, kMaxAreaGapPx)) << kAreaGapShift);
    r.size = static_cast<float>(p.size);
    r.min_size_ratio = static_cast<float>(p.min_size_ratio);
    r.density = static_cast<float>(p.density);
    r.min_density_ratio = static_cast<float>(p.min_density_ratio);
    r.hardness = static_cast<float>(p.hardness);
    r.color_blending = static_cast<float>(p.color_blending);
    r.dilution = static_cast<float>(p.dilution);
    r.persistence = static_cast<float>(p.persistence);
    r.spacing = static_cast<float>(p.spacing);
    r.tip_angle_deg = static_cast<float>(p.tip_angle_deg);
    r.roundness = static_cast<float>(p.roundness);
    r.texture_strength = static_cast<float>(p.texture_strength);
    const auto paint = static_cast<uint32_t>(std::clamp(p.smudge_paint, 0.0, 1.0) * kPercent + 0.5);
    r.reserved = static_cast<uint32_t>(p.mix_mode) | kSmudgeFieldsPresent | (paint << kSmudgePaintShift);
    return r;
}

void BrushStateStore::ApplyToBrushParams(const BrushStateRecord& r, BrushParams& p) noexcept {
    p.mode = static_cast<BrushPaintMode>(r.mode);
    uint16_t stab = static_cast<uint16_t>(r.stabilizer_flags & 0xFFFFu);
    if (stab <= static_cast<uint16_t>(StabilizerLevel::S7)) {
        p.stabilizer = static_cast<StabilizerLevel>(stab);
    }
    p.follow_direction = ((r.stabilizer_flags & (1u << 16)) != 0u);
    p.stay_in_area = ((r.stabilizer_flags & kStayInAreaFlag) != 0u);
    p.area_gap_px = std::min(static_cast<int>((r.stabilizer_flags >> kAreaGapShift) & kAreaGapMask), kMaxAreaGapPx);
    // Faixas do catálogo (F21a): as mesmas que este registro sempre aplicou.
    p.size = ClampParam(BrushParamId::Size, r.size);
    p.min_size_ratio = ClampParam(BrushParamId::MinSize, r.min_size_ratio);
    // Densidade 0 pinta 0 pixels: registro assim veio da roda sobre o slider (F15), nao de escolha.
    // Mantem a densidade que o chamador ja trouxe (padrao da ferramenta/preset); o proximo
    // salvamento regrava o valor sao e o arquivo se cura sozinho.
    if (r.density > 0) {
        p.density = ClampParam(BrushParamId::Density, r.density);
    }
    p.min_density_ratio = ClampParam(BrushParamId::MinDensity, r.min_density_ratio);
    p.hardness = ClampParam(BrushParamId::Hardness, r.hardness);
    p.color_blending = ClampParam(BrushParamId::Blend, r.color_blending);
    p.dilution = ClampParam(BrushParamId::Dilution, r.dilution);
    p.persistence = ClampParam(BrushParamId::Persistence, r.persistence);
    p.spacing = ClampParam(BrushParamId::Spacing, r.spacing);
    p.tip_angle_deg = ClampParam(BrushParamId::TipAngle, r.tip_angle_deg);
    p.roundness = ClampParam(BrushParamId::Roundness, r.roundness);
    p.texture_strength = ClampParam(BrushParamId::TextureStrength, r.texture_strength);
    if ((r.reserved & kSmudgeFieldsPresent) != 0u) {
        const uint32_t mix = r.reserved & kByteMask;
        if (mix <= static_cast<uint32_t>(ColorMixMode::Pigment)) {
            p.mix_mode = static_cast<ColorMixMode>(mix);
        }
        p.smudge_paint = std::min(((r.reserved >> kSmudgePaintShift) & kByteMask) / kPercent, 1.0);
    }
}

bool BrushStateStore::Compact(size_t keep_per_key) {
    if (!file_.is_open()) {
        return false;
    }

    struct KeyChain {
        uint64_t key_hash = 0;
        uint64_t seq = 0;
        std::vector<BrushStateRecord> records_oldest_first;
    };

    std::vector<KeyChain> chains;
    chains.reserve(slot_map_.size());
    for (uint32_t i = 0; i < header_.slot_count; ++i) {
        if (slots_[i].key_hash == 0) {
            continue;
        }
        auto hist = LoadHistory(slots_[i].key_hash, std::max<size_t>(1, keep_per_key));
        if (hist.empty()) {
            continue;
        }
        std::reverse(hist.begin(), hist.end());
        chains.push_back(KeyChain{slots_[i].key_hash, slots_[i].seq, std::move(hist)});
    }

    const uint32_t new_cap = std::max<uint32_t>(kDefaultBrushSlotCapacity,
        static_cast<uint32_t>(chains.size() + 32));
    BrushStateHeader new_hdr{};
    std::memcpy(new_hdr.magic, kBrushStateMagic, sizeof(kBrushStateMagic));
    new_hdr.version = kBrushStateVersion;
    new_hdr.slot_count = static_cast<uint32_t>(chains.size());
    new_hdr.slot_capacity = new_cap;
    new_hdr.index_offset = sizeof(BrushStateHeader);
    new_hdr.max_file_bytes = header_.max_file_bytes;

    std::vector<BrushStateSlot> new_slots(new_cap, BrushStateSlot{});
    std::vector<BrushStateRecord> flat_records;
    uint64_t cursor = new_hdr.index_offset + static_cast<uint64_t>(new_cap) * sizeof(BrushStateSlot);

    for (size_t idx = 0; idx < chains.size(); ++idx) {
        uint64_t prev_off = 0;
        for (auto rec : chains[idx].records_oldest_first) {
            rec.prev_offset = prev_off;
            rec.crc32 = RecordCrc(rec);
            prev_off = cursor;
            cursor += sizeof(BrushStateRecord);
            flat_records.push_back(rec);
        }
        new_slots[idx] = BrushStateSlot{chains[idx].key_hash, prev_off, chains[idx].seq};
    }

    new_hdr.log_write_offset = cursor;
    new_hdr.header_crc32 = HeaderCrc(new_hdr);

    file_.close();

    AtomicFileWriter writer(path_);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(&new_hdr), sizeof(new_hdr));
    writer.Stream().write(reinterpret_cast<const char*>(new_slots.data()),
                          static_cast<std::streamsize>(new_slots.size() * sizeof(BrushStateSlot)));
    if (!flat_records.empty()) {
        writer.Stream().write(reinterpret_cast<const char*>(flat_records.data()),
                              static_cast<std::streamsize>(flat_records.size() * sizeof(BrushStateRecord)));
    }
    if (writer.Commit() != Status::Success) {
        return false;
    }

    return Open(path_, header_.max_file_bytes);
}

} // namespace Draw
