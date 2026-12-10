#include "layout_state_io.hpp"
#include "atomic_file.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <type_traits>

namespace Draw {

namespace {

// Prefixo comum: magic (8 B) + versao (4 B), lido antes de saber qual struct usar.
constexpr size_t kLayoutPreambleBytes = sizeof(kLayoutStateMagic) + sizeof(uint32_t);

// v1 congelado: NAO editar. Arquivos antigos sao lidos com este layout exato.
struct LayoutBinaryHeaderV1 {
    char magic[8]{};
    uint32_t version = kLayoutStateVersionV1;
    int32_t win_x = 0;
    int32_t win_y = 0;
    int32_t win_w = 1400;
    int32_t win_h = 900;
    uint8_t maximized = 0;
    uint8_t color_tab_index = 0;
    uint8_t active_tool_id = 0;
    uint8_t active_category = 4;
    uint8_t stabilizer_level = 3;
    uint8_t transparent_active = 0;
    uint16_t reserved = 0;
    int32_t dock_layer_width = 0;
    int32_t dock_tool_width = 0;
    int32_t dock_color_width = 0;
    int32_t dock_scratchpad_width = 0;
    uint32_t primary_color_rgba = 0xFFE62828u;
    uint32_t secondary_color_rgba = 0xFFFFFFFFu;
    uint32_t preset_id_len = 0;
    uint32_t qt_geometry_len = 0;
    uint32_t qt_window_state_len = 0;
    uint32_t payload_crc32 = 0;
};

struct LayoutBinaryHeaderV2 {
    char magic[8]{};
    uint32_t version = kLayoutStateVersion;
    int32_t win_x = 0;
    int32_t win_y = 0;
    int32_t win_w = 1400;
    int32_t win_h = 900;
    uint8_t maximized = 0;
    uint8_t color_tab_index = 0;
    uint8_t active_tool_id = 0;
    uint8_t active_category = 4;
    uint8_t stabilizer_level = 3;
    uint8_t transparent_active = 0;
    uint16_t reserved = 0;
    int32_t dock_layer_width = 0;
    int32_t dock_tool_width = 0;
    int32_t dock_color_width = 0;
    int32_t dock_scratchpad_width = 0;
    uint32_t primary_color_rgba = 0xFFE62828u;
    uint32_t secondary_color_rgba = 0xFFFFFFFFu;
    // F11 — canvas flutuante (v2).
    uint8_t canvas_floating = 0;
    uint8_t floating_pad[3] = {0, 0, 0};
    int32_t floating_x = 0;
    int32_t floating_y = 0;
    int32_t floating_w = 0;
    int32_t floating_h = 0;
    // Blobs variaveis.
    uint32_t preset_id_len = 0;
    uint32_t qt_geometry_len = 0;
    uint32_t qt_window_state_len = 0;
    uint32_t payload_crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<LayoutBinaryHeaderV1>);
static_assert(std::is_trivially_copyable_v<LayoutBinaryHeaderV2>);

// Campos comuns as duas versoes, para nao duplicar a copia.
template <typename HeaderT>
void CopyCommonToHeader(HeaderT& hdr, const LayoutSnapshot& s) {
    std::memcpy(hdr.magic, kLayoutStateMagic, sizeof(kLayoutStateMagic));
    hdr.win_x = s.win_x;
    hdr.win_y = s.win_y;
    hdr.win_w = s.win_w;
    hdr.win_h = s.win_h;
    hdr.maximized = s.maximized;
    hdr.color_tab_index = s.color_tab_index;
    hdr.active_tool_id = s.active_tool_id;
    hdr.active_category = s.active_category;
    hdr.stabilizer_level = s.stabilizer_level;
    hdr.transparent_active = s.transparent_active;
    hdr.dock_layer_width = s.dock_layer_width;
    hdr.dock_tool_width = s.dock_tool_width;
    hdr.dock_color_width = s.dock_color_width;
    hdr.dock_scratchpad_width = s.dock_scratchpad_width;
    hdr.primary_color_rgba = s.primary_color_rgba;
    hdr.secondary_color_rgba = s.secondary_color_rgba;
    hdr.preset_id_len = static_cast<uint32_t>(s.active_preset_id.size());
    hdr.qt_geometry_len = static_cast<uint32_t>(s.qt_geometry.size());
    hdr.qt_window_state_len = static_cast<uint32_t>(s.qt_window_state.size());
}

template <typename HeaderT>
void CopyCommonFromHeader(LayoutSnapshot& snap, const HeaderT& hdr) {
    snap.win_x = hdr.win_x;
    snap.win_y = hdr.win_y;
    snap.win_w = hdr.win_w;
    snap.win_h = hdr.win_h;
    snap.maximized = hdr.maximized;
    snap.color_tab_index = hdr.color_tab_index;
    snap.active_tool_id = hdr.active_tool_id;
    snap.active_category = hdr.active_category;
    snap.stabilizer_level = hdr.stabilizer_level;
    snap.transparent_active = hdr.transparent_active;
    snap.dock_layer_width = hdr.dock_layer_width;
    snap.dock_tool_width = hdr.dock_tool_width;
    snap.dock_color_width = hdr.dock_color_width;
    snap.dock_scratchpad_width = hdr.dock_scratchpad_width;
    snap.primary_color_rgba = hdr.primary_color_rgba;
    snap.secondary_color_rgba = hdr.secondary_color_rgba;
}

// Anexa um blob (tamanho + bytes) ao buffer e ao CRC acumulado.
void AppendBlob(std::vector<uint8_t>& out, const void* data, size_t len, uint32_t& crc) {
    if (len == 0) {
        return;
    }
    const auto* bytes = static_cast<const uint8_t*>(data);
    out.insert(out.end(), bytes, bytes + len);
    crc = UpdateCrc32(data, len, crc);
}

// Extrai um blob do buffer e confere que ainda ha bytes suficientes.
bool ReadBlob(const uint8_t* bytes, size_t size, size_t& cursor, size_t len,
              std::vector<uint8_t>& out, uint32_t& io_crc) {
    if (len == 0) {
        return true;
    }
    if (len > size || cursor > size - len) {
        return false;
    }
    out.assign(bytes + cursor, bytes + cursor + len);
    cursor += len;
    io_crc = UpdateCrc32(out.data(), out.size(), io_crc);
    return true;
}

} // namespace

bool LayoutStateIO::Serialize(const LayoutSnapshot& s, std::vector<uint8_t>& out) {
    out.clear();

    LayoutBinaryHeaderV2 hdr{};
    CopyCommonToHeader(hdr, s);
    hdr.version = kLayoutStateVersion;
    hdr.canvas_floating = s.canvas_floating;
    hdr.floating_x = s.floating_x;
    hdr.floating_y = s.floating_y;
    hdr.floating_w = s.floating_w;
    hdr.floating_h = s.floating_h;

    // O buffer comeca com o cabecalho; o CRC cobre tudo menos o proprio campo de CRC.
    out.resize(sizeof(hdr));
    std::memcpy(out.data(), &hdr, sizeof(hdr));
    uint32_t crc = UpdateCrc32(out.data(), offsetof(LayoutBinaryHeaderV2, payload_crc32));

    if (!s.active_preset_id.empty()) {
        AppendBlob(out, s.active_preset_id.data(), s.active_preset_id.size(), crc);
    }
    if (!s.qt_geometry.empty()) {
        AppendBlob(out, s.qt_geometry.data(), s.qt_geometry.size(), crc);
    }
    if (!s.qt_window_state.empty()) {
        AppendBlob(out, s.qt_window_state.data(), s.qt_window_state.size(), crc);
    }

    const uint32_t payload_crc = ~crc;
    std::memcpy(out.data() + offsetof(LayoutBinaryHeaderV2, payload_crc32), &payload_crc,
                sizeof(payload_crc));
    return true;
}

namespace {

// Corpo comum as duas versoes: id de preset + geometria + estado da janela, com CRC.
template <typename HeaderT>
bool ParseBody(const uint8_t* bytes, size_t size, const HeaderT& hdr, LayoutSnapshot& snap) {
    size_t cursor = sizeof(hdr);
    uint32_t crc = UpdateCrc32(&hdr, offsetof(HeaderT, payload_crc32));

    if (hdr.preset_id_len > 0) {
        if (hdr.preset_id_len > size || cursor > size - hdr.preset_id_len) {
            return false;
        }
        snap.active_preset_id.assign(reinterpret_cast<const char*>(bytes + cursor),
                                     hdr.preset_id_len);
        cursor += hdr.preset_id_len;
        crc = UpdateCrc32(snap.active_preset_id.data(), snap.active_preset_id.size(), crc);
    }
    if (!ReadBlob(bytes, size, cursor, hdr.qt_geometry_len, snap.qt_geometry, crc) ||
        !ReadBlob(bytes, size, cursor, hdr.qt_window_state_len, snap.qt_window_state, crc)) {
        return false;
    }
    return (~crc) == hdr.payload_crc32;
}

template <typename HeaderT>
bool SizesAreSane(const HeaderT& hdr) noexcept {
    return hdr.preset_id_len <= kMaxLayoutPresetIdBytes &&
           hdr.qt_geometry_len <= kMaxLayoutBlobBytes &&
           hdr.qt_window_state_len <= kMaxLayoutBlobBytes;
}

// v1: sem canvas flutuante (campos ficam no default).
bool ParseV1(const uint8_t* bytes, size_t size, LayoutSnapshot& out_s) {
    if (size < sizeof(LayoutBinaryHeaderV1)) {
        return false;
    }
    LayoutBinaryHeaderV1 hdr{};
    std::memcpy(&hdr, bytes, sizeof(hdr));
    if (std::memcmp(hdr.magic, kLayoutStateMagic, sizeof(kLayoutStateMagic)) != 0 ||
        !SizesAreSane(hdr)) {
        return false;
    }

    LayoutSnapshot snap;
    CopyCommonFromHeader(snap, hdr);
    if (!ParseBody(bytes, size, hdr, snap)) {
        return false;
    }
    out_s = std::move(snap);
    return true;
}

bool ParseV2(const uint8_t* bytes, size_t size, LayoutSnapshot& out_s) {
    if (size < sizeof(LayoutBinaryHeaderV2)) {
        return false;
    }
    LayoutBinaryHeaderV2 hdr{};
    std::memcpy(&hdr, bytes, sizeof(hdr));
    if (std::memcmp(hdr.magic, kLayoutStateMagic, sizeof(kLayoutStateMagic)) != 0 ||
        !SizesAreSane(hdr)) {
        return false;
    }

    LayoutSnapshot snap;
    CopyCommonFromHeader(snap, hdr);
    snap.canvas_floating = hdr.canvas_floating;
    snap.floating_x = hdr.floating_x;
    snap.floating_y = hdr.floating_y;
    snap.floating_w = hdr.floating_w;
    snap.floating_h = hdr.floating_h;
    if (!ParseBody(bytes, size, hdr, snap)) {
        return false;
    }
    out_s = std::move(snap);
    return true;
}

} // namespace

bool LayoutStateIO::Deserialize(const uint8_t* bytes, size_t size, LayoutSnapshot& out_s) {
    if (!bytes || size < kLayoutPreambleBytes) {
        return false;
    }
    if (std::memcmp(bytes, kLayoutStateMagic, sizeof(kLayoutStateMagic)) != 0) {
        return false;
    }
    uint32_t version = 0;
    std::memcpy(&version, bytes + sizeof(kLayoutStateMagic), sizeof(version));

    if (version == kLayoutStateVersionV1) {
        return ParseV1(bytes, size, out_s);
    }
    if (version == kLayoutStateVersion) {
        return ParseV2(bytes, size, out_s);
    }
    return false;
}

bool LayoutStateIO::Save(const std::string& path, const LayoutSnapshot& s) {
    std::filesystem::path fs_path(path);
    if (fs_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(fs_path.parent_path(), ec);
    }

    std::vector<uint8_t> bytes;
    if (!Serialize(s, bytes)) {
        return false;
    }

    AtomicFileWriter writer(path);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(bytes.data()),
                          static_cast<std::streamsize>(bytes.size()));
    return writer.Commit() == Status::Success;
}

bool LayoutStateIO::Load(const std::string& path, LayoutSnapshot& out_s) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    if ((!in.eof() && in.fail()) || bytes.size() > kMaxLayoutFileBytes) {
        return false;
    }
    return Deserialize(bytes.data(), bytes.size(), out_s);
}

} // namespace Draw
