#include "brush_state_store.hpp"
#include "atomic_file.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <type_traits>

namespace Draw {

static_assert(std::is_trivially_copyable_v<BrushStateHeader>);
static_assert(std::is_trivially_copyable_v<BrushStateSlot>);
static_assert(std::is_trivially_copyable_v<BrushStateRecord>);

namespace {

[[nodiscard]] uint32_t HeaderCrc(const BrushStateHeader& h) noexcept {
    return ComputeCrc32(&h, offsetof(BrushStateHeader, header_crc32));
}

[[nodiscard]] uint32_t RecordCrc(const BrushStateRecord& r) noexcept {
    return ComputeCrc32(&r, offsetof(BrushStateRecord, crc32));
}

} // namespace

BrushStateStore::~BrushStateStore() {
    Close();
}

uint64_t BrushStateStore::HashKey(std::string_view key) noexcept {
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : key) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return (h == 0) ? 1ull : h;
}

uint64_t BrushStateStore::ToolKey(uint8_t tool_id) noexcept {
    return HashKey("tool:" + std::to_string(static_cast<unsigned int>(tool_id)));
}

uint64_t BrushStateStore::PresetKey(std::string_view preset_id) noexcept {
    std::string full = "preset:";
    full.append(preset_id);
    return HashKey(full);
}

void BrushStateStore::Close() noexcept {
    if (file_.is_open()) {
        file_.flush();
        file_.close();
    }
    slots_.clear();
    slot_map_.clear();
}

bool BrushStateStore::InitializeEmptyFile(uint64_t max_file_bytes) {
    Close();
    std::filesystem::path fs_path(path_);
    if (fs_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(fs_path.parent_path(), ec);
    }

    header_ = BrushStateHeader{};
    std::memcpy(header_.magic, kBrushStateMagic, sizeof(kBrushStateMagic));
    header_.version = kBrushStateVersion;
    header_.slot_count = 0;
    header_.slot_capacity = kDefaultBrushSlotCapacity;
    header_.index_offset = sizeof(BrushStateHeader);
    header_.log_write_offset = sizeof(BrushStateHeader) +
        static_cast<uint64_t>(header_.slot_capacity) * sizeof(BrushStateSlot);
    header_.max_file_bytes = std::max<uint64_t>(max_file_bytes,
        header_.log_write_offset + sizeof(BrushStateRecord) * 4);
    header_.header_crc32 = HeaderCrc(header_);

    slots_.assign(header_.slot_capacity, BrushStateSlot{});
    slot_map_.clear();

    AtomicFileWriter writer(path_);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(&header_), sizeof(header_));
    writer.Stream().write(reinterpret_cast<const char*>(slots_.data()),
                          static_cast<std::streamsize>(slots_.size() * sizeof(BrushStateSlot)));
    if (writer.Commit() != Status::Success) {
        return false;
    }

    file_.open(path_, std::ios::in | std::ios::out | std::ios::binary);
    return file_.is_open();
}

bool BrushStateStore::Open(std::string path, uint64_t max_file_bytes) {
    Close();
    path_ = std::move(path);

    if (!std::filesystem::exists(path_)) {
        return InitializeEmptyFile(max_file_bytes);
    }

    file_.open(path_, std::ios::in | std::ios::out | std::ios::binary);
    if (!file_.is_open()) {
        return InitializeEmptyFile(max_file_bytes);
    }

    BrushStateHeader hdr{};
    file_.seekg(0, std::ios::beg);
    file_.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (!file_ || std::memcmp(hdr.magic, kBrushStateMagic, sizeof(kBrushStateMagic)) != 0 ||
        hdr.version != kBrushStateVersion || hdr.header_crc32 != HeaderCrc(hdr) ||
        hdr.slot_capacity == 0 || hdr.slot_count > hdr.slot_capacity) {
        return InitializeEmptyFile(max_file_bytes);
    }

    header_ = hdr;
    header_.max_file_bytes = std::max<uint64_t>(max_file_bytes,
        header_.index_offset + static_cast<uint64_t>(header_.slot_capacity) * sizeof(BrushStateSlot) +
        sizeof(BrushStateRecord) * 4);

    slots_.assign(header_.slot_capacity, BrushStateSlot{});
    file_.seekg(static_cast<std::streamoff>(header_.index_offset), std::ios::beg);
    file_.read(reinterpret_cast<char*>(slots_.data()),
               static_cast<std::streamsize>(header_.slot_capacity * sizeof(BrushStateSlot)));
    if (!file_) {
        return InitializeEmptyFile(max_file_bytes);
    }

    slot_map_.clear();
    for (uint32_t i = 0; i < header_.slot_count; ++i) {
        if (slots_[i].key_hash != 0) {
            slot_map_[slots_[i].key_hash] = i;
        }
    }
    return true;
}

bool BrushStateStore::ReadRecordAt(uint64_t offset, BrushStateRecord& out_rec, bool* out_crc_valid) const {
    const uint64_t min_data_off = header_.index_offset +
        static_cast<uint64_t>(header_.slot_capacity) * sizeof(BrushStateSlot);
    if (!file_.is_open() || offset < min_data_off ||
        offset + sizeof(BrushStateRecord) > header_.log_write_offset) {
        if (out_crc_valid) {
            *out_crc_valid = false;
        }
        return false;
    }
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    BrushStateRecord rec{};
    file_.read(reinterpret_cast<char*>(&rec), sizeof(rec));
    if (!file_) {
        if (out_crc_valid) {
            *out_crc_valid = false;
        }
        return false;
    }
    const bool crc_ok = (rec.crc32 == RecordCrc(rec));
    if (out_crc_valid) {
        *out_crc_valid = crc_ok;
    }
    out_rec = rec;
    return crc_ok;
}

bool BrushStateStore::FallbackScanLatest(uint64_t key_hash, uint64_t below_offset,
                                         BrushStateRecord& out_rec) const {
    const uint64_t min_data_off = header_.index_offset +
        static_cast<uint64_t>(header_.slot_capacity) * sizeof(BrushStateSlot);
    uint64_t cursor = std::min(below_offset, header_.log_write_offset);
    for (size_t steps = 0; cursor >= min_data_off + sizeof(BrushStateRecord) && steps < 256; ++steps) {
        cursor -= sizeof(BrushStateRecord);
        BrushStateRecord rec{};
        bool crc_ok = false;
        if (ReadRecordAt(cursor, rec, &crc_ok) && crc_ok && rec.key_hash == key_hash) {
            out_rec = rec;
            return true;
        }
    }
    return false;
}

bool BrushStateStore::LoadLatest(uint64_t key_hash, BrushStateRecord& out_rec) const {
    auto it = slot_map_.find(key_hash);
    if (it == slot_map_.end()) {
        return false;
    }
    uint64_t off = slots_[it->second].latest_offset;
    for (size_t hops = 0; off != 0 && hops < 16; ++hops) {
        BrushStateRecord rec{};
        bool crc_ok = false;
        if (ReadRecordAt(off, rec, &crc_ok) && crc_ok && rec.key_hash == key_hash) {
            out_rec = rec;
            return true;
        }
        if (rec.key_hash == key_hash && rec.prev_offset > 0 && rec.prev_offset < off) {
            off = rec.prev_offset;
        } else {
            return FallbackScanLatest(key_hash, off, out_rec);
        }
    }
    return false;
}

std::vector<BrushStateRecord> BrushStateStore::LoadHistory(uint64_t key_hash, size_t max_items) const {
    std::vector<BrushStateRecord> result;
    auto it = slot_map_.find(key_hash);
    if (it == slot_map_.end() || max_items == 0) {
        return result;
    }
    uint64_t off = slots_[it->second].latest_offset;
    while (off != 0 && result.size() < max_items) {
        BrushStateRecord rec{};
        bool crc_ok = false;
        if (!ReadRecordAt(off, rec, &crc_ok) || !crc_ok || rec.key_hash != key_hash) {
            break;
        }
        result.push_back(rec);
        if (rec.prev_offset >= off) {
            break;
        }
        off = rec.prev_offset;
    }
    return result;
}

bool BrushStateStore::WriteHeader() {
    header_.header_crc32 = HeaderCrc(header_);
    file_.clear();
    file_.seekp(0, std::ios::beg);
    file_.write(reinterpret_cast<const char*>(&header_), sizeof(header_));
    return static_cast<bool>(file_);
}

bool BrushStateStore::WriteSlot(size_t slot_idx) {
    if (slot_idx >= slots_.size()) {
        return false;
    }
    const uint64_t off = header_.index_offset + static_cast<uint64_t>(slot_idx) * sizeof(BrushStateSlot);
    file_.clear();
    file_.seekp(static_cast<std::streamoff>(off), std::ios::beg);
    file_.write(reinterpret_cast<const char*>(&slots_[slot_idx]), sizeof(BrushStateSlot));
    return static_cast<bool>(file_);
}

bool BrushStateStore::SaveState(uint64_t key_hash, const BrushStateRecord& record) {
    if (!file_.is_open() || key_hash == 0) {
        return false;
    }

    const bool needs_new_slot = (slot_map_.find(key_hash) == slot_map_.end());
    const bool hits_size_cap = (header_.log_write_offset + sizeof(BrushStateRecord) > header_.max_file_bytes);
    const bool hits_slot_cap = (needs_new_slot && header_.slot_count >= header_.slot_capacity);

    if (hits_size_cap || hits_slot_cap) {
        if (!Compact(kDefaultBrushHistoryPerKey)) {
            return false;
        }
    }

    size_t slot_idx = 0;
    auto it = slot_map_.find(key_hash);
    if (it != slot_map_.end()) {
        slot_idx = it->second;
    } else {
        if (header_.slot_count >= header_.slot_capacity) {
            return false;
        }
        slot_idx = header_.slot_count++;
        slots_[slot_idx] = BrushStateSlot{key_hash, 0, 0};
        slot_map_[key_hash] = slot_idx;
    }

    BrushStateRecord rec = record;
    rec.key_hash = key_hash;
    rec.prev_offset = slots_[slot_idx].latest_offset;
    rec.crc32 = RecordCrc(rec);

    const uint64_t write_off = header_.log_write_offset;
    file_.clear();
    file_.seekp(static_cast<std::streamoff>(write_off), std::ios::beg);
    file_.write(reinterpret_cast<const char*>(&rec), sizeof(rec));
    if (!file_) {
        return false;
    }
    file_.flush();

    slots_[slot_idx].latest_offset = write_off;
    slots_[slot_idx].seq += 1;
    header_.log_write_offset = write_off + sizeof(rec);

    if (!WriteSlot(slot_idx) || !WriteHeader()) {
        return false;
    }
    file_.flush();
    return true;
}

void BrushStateStore::Flush() noexcept {
    if (file_.is_open()) {
        file_.flush();
    }
}

} // namespace Draw
