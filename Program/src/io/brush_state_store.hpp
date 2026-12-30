#pragma once

#include "../brush/brush_params.hpp"
#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Draw {

inline constexpr char kBrushStateMagic[8] = {'D', 'R', 'A', 'W', 'B', 'R', 'S', '1'};
inline constexpr uint32_t kBrushStateVersion = 1;
inline constexpr uint32_t kDefaultBrushSlotCapacity = 128;
inline constexpr uint64_t kDefaultMaxBrushStateBytes = 5ull * 1024ull * 1024ull; // 5 MB
inline constexpr size_t kDefaultBrushHistoryPerKey = 10;

struct BrushStateHeader {
    char magic[8]{};
    uint32_t version = kBrushStateVersion;
    uint32_t slot_count = 0;
    uint32_t slot_capacity = kDefaultBrushSlotCapacity;
    uint32_t reserved = 0;
    uint64_t index_offset = 0;
    uint64_t log_write_offset = 0;
    uint64_t max_file_bytes = kDefaultMaxBrushStateBytes;
    uint32_t header_crc32 = 0;
    uint32_t pad = 0;
};

struct BrushStateSlot {
    uint64_t key_hash = 0;
    uint64_t latest_offset = 0;
    uint64_t seq = 0;
};

// Registro compacto de estado de ferramenta/pincel (~4 bytes por campo numérico).
struct BrushStateRecord {
    uint64_t key_hash = 0;
    uint64_t prev_offset = 0;
    uint32_t mode = 0;
    uint32_t stabilizer_flags = 0; // bits [0..15]: stabilizer level; bit 16: follow_direction; bit 17: stay_in_area; bits [18..23]: area_gap_px
    float size = 15.0f;
    float min_size_ratio = 0.0f;
    float density = 1.0f;
    float min_density_ratio = 0.0f;
    float hardness = 0.8f;
    float color_blending = 0.5f;
    float dilution = 0.0f;
    float persistence = 0.7f;
    float spacing = 0.08f;
    float tip_angle_deg = 0.0f;
    float roundness = 1.0f;
    float texture_strength = 0.0f;
    uint32_t reserved = 0;
    uint32_t crc32 = 0;
};

// Repositório binário indexado por offsets no header para leitura O(1) e escrita leve incremental.
class BrushStateStore {
public:
    BrushStateStore() = default;
    ~BrushStateStore();

    BrushStateStore(const BrushStateStore&) = delete;
    BrushStateStore& operator=(const BrushStateStore&) = delete;

    [[nodiscard]] static uint64_t HashKey(std::string_view key) noexcept;
    [[nodiscard]] static uint64_t ToolKey(uint8_t tool_id) noexcept;
    [[nodiscard]] static uint64_t PresetKey(std::string_view preset_id) noexcept;

    [[nodiscard]] static BrushStateRecord FromBrushParams(uint64_t key_hash, const BrushParams& params) noexcept;
    static void ApplyToBrushParams(const BrushStateRecord& rec, BrushParams& params) noexcept;

    bool Open(std::string path, uint64_t max_file_bytes = kDefaultMaxBrushStateBytes);
    void Close() noexcept;

    [[nodiscard]] bool IsOpen() const noexcept { return file_.is_open(); }
    [[nodiscard]] bool LoadLatest(uint64_t key_hash, BrushStateRecord& out_rec) const;
    [[nodiscard]] std::vector<BrushStateRecord> LoadHistory(uint64_t key_hash,
                                                            size_t max_items = kDefaultBrushHistoryPerKey) const;
    bool SaveState(uint64_t key_hash, const BrushStateRecord& record);
    bool Compact(size_t keep_per_key = kDefaultBrushHistoryPerKey);
    void Flush() noexcept;

    [[nodiscard]] uint64_t FileSizeBytes() const noexcept { return header_.log_write_offset; }
    [[nodiscard]] size_t SlotCount() const noexcept { return header_.slot_count; }
    [[nodiscard]] const std::string& FilePath() const noexcept { return path_; }

private:
    std::string path_;
    mutable std::fstream file_;
    BrushStateHeader header_{};
    std::vector<BrushStateSlot> slots_;
    std::unordered_map<uint64_t, size_t> slot_map_;

    bool InitializeEmptyFile(uint64_t max_file_bytes);
    bool ReadRecordAt(uint64_t offset, BrushStateRecord& out_rec, bool* out_crc_valid = nullptr) const;
    bool FallbackScanLatest(uint64_t key_hash, uint64_t below_offset, BrushStateRecord& out_rec) const;
    bool WriteHeader();
    bool WriteSlot(size_t slot_idx);
};

} // namespace Draw
