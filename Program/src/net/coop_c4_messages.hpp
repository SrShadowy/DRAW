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
inline constexpr size_t kDeltaTileHeaderBytes = 21;

struct DeltaTileEntry {
    int32_t tx = 0;
    int32_t ty = 0;
    uint32_t base_version = 0;
    // ZlibXor: a diferença para o conteúdo oficial na `base_version`; `content_crc` é o do conteúdo novo.
    TileEncoding encoding = TileEncoding::Empty;
    uint32_t content_crc = 0;
    Bytes data;
};

struct DeltaSubmitMsg {
    uint32_t client_ref = 0;
    int32_t layer_id = -1;
    std::vector<DeltaTileEntry> tiles;
    bool more = false;   // delta maior que um quadro: o Host junta as partes antes de aplicar
    MaskChange mask;     // F25: só no plano da máscara; com ela o delta pode não ter ladrilho nenhum
};

// Mover por comando: uma mensagem para o gesto inteiro (uma camada, várias ou uma pasta, com as máscaras).
// O plano `i` responde pelo pedido `client_ref + i`; o Host trata cada um como uma edição.
inline constexpr size_t kMaxMovePlanes = 4096;
struct MoveSubmitMsg {
    uint32_t client_ref = 0;
    PlaneMove move;
    std::vector<int32_t> planes;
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
[[nodiscard]] Bytes Encode(const MoveSubmitMsg& m);
[[nodiscard]] Bytes Encode(const TileVersionsMsg& m);
[[nodiscard]] Bytes Encode(const UndoRequestMsg& m);
[[nodiscard]] Bytes Encode(const RedoRequestMsg& m);
[[nodiscard]] Bytes Encode(const LayerChecksumMsg& m);
[[nodiscard]] Bytes Encode(const ResyncRequestMsg& m);

[[nodiscard]] std::optional<DeltaSubmitMsg> DecodeDeltaSubmit(const Bytes& p);
[[nodiscard]] std::optional<MoveSubmitMsg> DecodeMoveSubmit(const Bytes& p);
[[nodiscard]] std::optional<TileVersionsMsg> DecodeTileVersions(const Bytes& p);
[[nodiscard]] std::optional<UndoRequestMsg> DecodeUndoRequest(const Bytes& p);
[[nodiscard]] std::optional<RedoRequestMsg> DecodeRedoRequest(const Bytes& p);
[[nodiscard]] std::optional<LayerChecksumMsg> DecodeLayerChecksum(const Bytes& p);
[[nodiscard]] std::optional<ResyncRequestMsg> DecodeResyncRequest(const Bytes& p);

} // namespace Draw::Coop
