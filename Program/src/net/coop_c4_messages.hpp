#pragma once

// Mensagens da F14/C4: submissao de deltas por versao (CAS), desfazer cooperativo e checksum.
// Codificacao pura (sem Qt); validacao estrita na decodificacao.

#include "coop_edit_messages.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace Draw::Coop {

inline constexpr size_t kMaxDeltaTilesPerMsg = 4096;
// Bytes fixos: da mensagem (ref, camada, mais, máscara antes e depois, quantidade) e de cada
// tile.
inline constexpr size_t kDeltaHeaderBytes = 15;
inline constexpr size_t kDeltaTileHeaderBytes = 17;

struct DeltaTileEntry {
    int32_t tx = 0;
    int32_t ty = 0;
    uint32_t base_version = 0;
    TileEncoding encoding = TileEncoding::Empty;
    Bytes data;
};

struct DeltaSubmitMsg {
    uint32_t client_ref = 0;
    int32_t layer_id = -1;
    std::vector<DeltaTileEntry> tiles;
    bool more = false;   // delta maior que um quadro: o Host junta as partes antes de aplicar
    MaskChange mask;     // F25: só no plano da máscara; com ela o delta pode não ter ladrilho nenhum
};

// Versao oficial de cada tile ja editado: sem isso quem entra depois partiria do zero no CAS.
struct TileVersionEntry {
    int32_t layer_id = -1;
    int32_t tx = 0;
    int32_t ty = 0;
    uint32_t version = 0;
};

struct TileVersionsMsg {
    std::vector<TileVersionEntry> entries;   // ate kMaxDeltaTilesPerMsg por quadro
};

struct UndoRequestMsg {
    uint32_t client_ref = 0;
    uint64_t target_seq = 0;
};

// MESMA forma do UNDO_REQUEST: target_seq e o seq do COMMIT de Undo que se quer refazer.
struct RedoRequestMsg {
    uint32_t client_ref = 0;
    uint64_t target_seq = 0;
};

struct LayerChecksumMsg {
    int32_t layer_id = -1;
    uint32_t crc32 = 0;
};

// Vazio em `tiles` = a camada inteira; senão só esses ladrilhos (protocolo 10).
struct ResyncRequestMsg {
    int32_t layer_id = -1;
    std::vector<std::pair<int32_t, int32_t>> tiles;   // até kMaxDeltaTilesPerMsg
};

[[nodiscard]] Bytes Encode(const DeltaSubmitMsg& m);
[[nodiscard]] Bytes Encode(const TileVersionsMsg& m);
[[nodiscard]] Bytes Encode(const UndoRequestMsg& m);
[[nodiscard]] Bytes Encode(const RedoRequestMsg& m);
[[nodiscard]] Bytes Encode(const LayerChecksumMsg& m);
[[nodiscard]] Bytes Encode(const ResyncRequestMsg& m);

[[nodiscard]] std::optional<DeltaSubmitMsg> DecodeDeltaSubmit(const Bytes& p);
[[nodiscard]] std::optional<TileVersionsMsg> DecodeTileVersions(const Bytes& p);
[[nodiscard]] std::optional<UndoRequestMsg> DecodeUndoRequest(const Bytes& p);
[[nodiscard]] std::optional<RedoRequestMsg> DecodeRedoRequest(const Bytes& p);
[[nodiscard]] std::optional<LayerChecksumMsg> DecodeLayerChecksum(const Bytes& p);
[[nodiscard]] std::optional<ResyncRequestMsg> DecodeResyncRequest(const Bytes& p);

} // namespace Draw::Coop
