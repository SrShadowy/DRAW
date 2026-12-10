#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

inline constexpr char kLayoutStateMagic[8] = {'D', 'R', 'A', 'W', 'L', 'A', 'Y', '1'};
// v2: acrescenta o canvas flutuante (F11). v1 continua legivel.
inline constexpr uint32_t kLayoutStateVersion = 2;
inline constexpr uint32_t kLayoutStateVersionV1 = 1;
// Teto do id de preset e de cada blob (geometria/estado do Qt). Acima disso e corrupcao.
inline constexpr uint32_t kMaxLayoutPresetIdBytes = 4096;
inline constexpr size_t kMaxLayoutBlobBytes = 4u * 1024u * 1024u;
// Teto do arquivo inteiro: cabecalho + os tres blobs no limite. Evita ler arquivo absurdo.
inline constexpr size_t kMaxLayoutFileBytes =
    kMaxLayoutBlobBytes * 3u + kMaxLayoutPresetIdBytes + 4096u;

// Estrutura explícita de layout da janela, larguras dos docks e estado da UI (Nível 1).
struct LayoutSnapshot {
    int32_t win_x = 0;
    int32_t win_y = 0;
    int32_t win_w = 1400;
    int32_t win_h = 900;
    uint8_t maximized = 0;
    uint8_t color_tab_index = 0;
    uint8_t active_tool_id = 0;
    uint8_t active_category = 4; // ToolCategory::Pen
    uint8_t stabilizer_level = 3;
    uint8_t transparent_active = 0;
    uint16_t reserved = 0;

    int32_t dock_layer_width = 0;
    int32_t dock_tool_width = 0;
    int32_t dock_color_width = 0;
    int32_t dock_scratchpad_width = 0;

    uint32_t primary_color_rgba = 0xFFE62828u;
    uint32_t secondary_color_rgba = 0xFFFFFFFFu;

    std::string active_preset_id;
    std::vector<uint8_t> qt_geometry;
    std::vector<uint8_t> qt_window_state;

    // F11 — canvas flutuante. Campo novo SEMPRE no fim (contrato publico desde F0).
    uint8_t canvas_floating = 0;
    int32_t floating_x = 0;
    int32_t floating_y = 0;
    int32_t floating_w = 0;
    int32_t floating_h = 0;
};

class LayoutStateIO {
public:
    static bool Save(const std::string& path, const LayoutSnapshot& snapshot);
    // Aceita v1 (sem canvas flutuante) e v2.
    static bool Load(const std::string& path, LayoutSnapshot& out_snapshot);

    // F9b: os perfis de workspace embutem um LayoutSnapshot. Em vez de um segundo serializador,
    // o formato do draw_layout.bin e reaproveitado em memoria (mesmo magic/versao/CRC).
    static bool Serialize(const LayoutSnapshot& snapshot, std::vector<uint8_t>& out_bytes);
    static bool Deserialize(const uint8_t* bytes, size_t size, LayoutSnapshot& out_snapshot);
};

} // namespace Draw
