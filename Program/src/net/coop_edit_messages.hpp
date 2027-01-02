#pragma once

// Mensagens de EDICAO do Draw Coop (F14/C2): tracos, commits de tiles, camadas e permissoes.
// Contrato em agents/16_coop_protocol_spec.md §5, §6 e §6b. Codificacao pura (sem Qt).

#include "coop_move.hpp"
#include "coop_plane.hpp"
#include "coop_protocol.hpp"

#include "../core/layers/layer.hpp"

#include "../brush/brush_params.hpp"
#include "../brush/stroke_copy.hpp"
#include "../brush/stroke_point.hpp"
#include "../core/base/types.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Draw::Coop {

// Pontos por quadro: o convidado fecha o lote ao chegar aqui (256 pontos ~= 12 KiB de payload), e um
// quadro com mais que isso é recusado — quem recebe pinta o quadro inteiro de uma vez.
inline constexpr size_t kStrokeBatchMaxPoints = 256;
inline constexpr size_t kMaxPointsPerFrame = kStrokeBatchMaxPoints;
inline constexpr size_t kMaxLayerNameBytes = 128;
inline constexpr size_t kMaxResourceNameBytes = 128;
inline constexpr size_t kMaxTipFrames = 32;   // cabe folgado no cache de 64 pontas do host
inline constexpr size_t kMaxOwnedLayers = 4096;
inline constexpr double kMaxBrushSizePx = 5000.0;     // teto de sanidade para entrada da rede
inline constexpr double kMaxCanvasCoord = 1.0e6;      // pontos fora disso sao lixo

enum class RoomMode : uint8_t { PerLayer = 0, Free = 1, HostOnly = 2 };

enum class CommitKind : uint8_t { Stroke = 0, LayerAdd = 1, LayerMerge = 2, LayerCopy = 3,
                                 Delta = 4, Undo = 5, Redo = 6 };

// ZlibXor (protocolo 9, só nos pixels de CommitTile): zlib da diferença (XOR) para o conteúdo que
// o ladrilho tinha antes do commit. O Host só usa quando todos os participantes têm esse conteúdo.
// Same (protocolo 10): o conteúdo é o que o AUTOR do commit já mandou; vai só o CRC, e ele confere.
// Superseded (protocolo 10): um commit mais novo, que vem atrás na mesma fila, já traz este ladrilho
// inteiro; quem recebe pula. O quadro fica no lugar para a contagem do fluxo confiável não mudar.
enum class TileEncoding : uint8_t { Empty = 0, Zlib = 1, ZlibXor = 2, Same = 3, Superseded = 4 };

enum class RejectedReason : uint8_t {
    NotAllowed = 1,    // camada de outro dono / modo da sala nao permite
    NoSuchLayer = 2,
    Invalid = 3,
    Conflict = 4,      // versao do tile mudou antes do delta/undo (CAS)
};

// Add: camada nova acima de `above_layer_id`. MergeDown: mescla `above_layer_id` na de baixo.
// Duplicate: copia `above_layer_id` (a copia fica acima dela). Os dois ultimos mexem em pixels:
// o Host responde com LAYER_TREE + COMMIT (C3a).
// MergeVisible/Flatten (F52, protocolo 8): o Host mescla as camadas à mostra (ou achata tudo) numa
// camada nova dele; vai como árvore + dono + pixels, como a duplicata.
enum class LayerOpKind : uint8_t { Add = 1, MergeDown = 2, Duplicate = 3, MergeVisible = 4, Flatten = 5 };

struct RoomSettingsMsg { RoomMode mode = RoomMode::PerLayer; };

struct StrokeBeginMsg {
    uint32_t client_ref = 0;
    int32_t layer_id = -1;   // plano: a camada ou a máscara dela (coop_plane.hpp)
    BrushParams params;     // se custom_tip_hash != 0, ponta vem de CustomTipData cacheada
    Color32 color;
    uint64_t custom_tip_hash = 0;
    uint16_t author = 0;
    // F17: quadros da ponta animada, cada um enviado antes por CustomTipData (como a custom_tip).
    std::vector<uint64_t> frame_hashes;
    uint64_t texture_hash = 0;   // F19: textura de padrão, também por CustomTipData
    // F41f (protocolo 9): cópias da simetria. O Host refaz o original e cada cópia, ponto a ponto,
    // na mesma ordem de quem pintou; o gesto inteiro é um commit só (um desfazer na sala).
    StrokeCopies copies;
};

struct StrokePointsMsg {
    uint32_t client_ref = 0;
    std::vector<StrokePoint> points;
    uint16_t author = 0;
};

struct StrokeEndMsg {
    uint32_t client_ref = 0;
    uint16_t author = 0;
};

struct CustomTipDataMsg {
    uint64_t tip_hash = 0;
    uint16_t width = 0;
    uint16_t height = 0;
    std::string name;
    Bytes compressed_mask;
};

struct CommitMsg {
    uint64_t seq = 0;
    uint16_t author = 0;
    uint32_t client_ref = 0;
    CommitKind kind = CommitKind::Stroke;
    int32_t layer_id = -1;   // plano: a camada ou a máscara dela (coop_plane.hpp)
    uint32_t tile_count = 0;
    // F21h (protocolo 6): relógio de secagem do Host DEPOIS deste commit; a réplica adota.
    uint32_t wet_clock = 0;
    // F25 (protocolo 11): como a máscara da camada fica depois deste commit (só no plano dela).
    MaskState mask_state = MaskState::Unchanged;
    // Protocolo 18: o plano inteiro andou isto. Não vem ladrilho nenhum: quem recebe desloca o que tem.
    PlaneMove move;
    uint32_t move_crc = 0;   // CrcOfShift do resultado: não fechou = o que havia aqui não era o oficial
};

struct CommitTileMsg {
    uint64_t seq = 0;
    // A mesma do cabeçalho do commit (que é a que a réplica usa): deixa a fila do Host reconhecer o
    // ladrilho sem abrir o commit inteiro.
    int32_t layer_id = -1;
    int32_t tx = 0;
    int32_t ty = 0;
    uint32_t version = 0;
    // CRC-32 do conteúdo do ladrilho depois do commit (só com `ZlibXor` e `Same`). Quem recebe
    // confere: se a base dele não era a do Host, o resultado não bate e ele pede o ladrilho de novo.
    uint32_t content_crc = 0;
    TileEncoding encoding = TileEncoding::Empty;
    Bytes data;
    // F21h (protocolo 6): o ladrilho de umidade do Host na mesma posição (Empty = seco).
    TileEncoding wet_encoding = TileEncoding::Empty;
    Bytes wet_data;
};

struct RejectedMsg {
    uint32_t client_ref = 0;
    RejectedReason reason = RejectedReason::Invalid;
    std::string detail;
};

struct LayerOpRequestMsg {
    uint32_t client_ref = 0;
    LayerOpKind op = LayerOpKind::Add;
    std::string name;
    int32_t above_layer_id = -1;   // -1 = no topo
    LayerType layer_type = LayerType::Raster;   // C3b: permite camada Linework
};

struct LayerOpMsg {
    uint64_t seq = 0;
    uint16_t author = 0;
    uint32_t client_ref = 0;
    LayerOpKind op = LayerOpKind::Add;
    int32_t layer_id = -1;         // id ALOCADO pelo Host
    std::string name;
    int32_t above_layer_id = -1;
    LayerType layer_type = LayerType::Raster;
};

struct LayerOwnerMsg { int32_t layer_id = -1; uint16_t owner = 0; };

struct LayerOwnersMsg { std::vector<LayerOwnerMsg> owners; };

[[nodiscard]] Bytes Encode(const RoomSettingsMsg& m);
[[nodiscard]] Bytes Encode(const StrokeBeginMsg& m);
[[nodiscard]] Bytes Encode(const StrokePointsMsg& m);
[[nodiscard]] Bytes Encode(const StrokeEndMsg& m);
[[nodiscard]] Bytes Encode(const CommitMsg& m);
[[nodiscard]] Bytes Encode(const CommitTileMsg& m);
[[nodiscard]] Bytes Encode(const RejectedMsg& m);
[[nodiscard]] Bytes Encode(const LayerOpRequestMsg& m);
[[nodiscard]] Bytes Encode(const LayerOpMsg& m);
[[nodiscard]] Bytes Encode(const LayerOwnerMsg& m);
[[nodiscard]] Bytes Encode(const LayerOwnersMsg& m);
[[nodiscard]] Bytes Encode(const CustomTipDataMsg& m);

[[nodiscard]] std::optional<RoomSettingsMsg> DecodeRoomSettings(const Bytes& p);
[[nodiscard]] std::optional<StrokeBeginMsg> DecodeStrokeBegin(const Bytes& p);
[[nodiscard]] std::optional<StrokePointsMsg> DecodeStrokePoints(const Bytes& p);
[[nodiscard]] std::optional<StrokeEndMsg> DecodeStrokeEnd(const Bytes& p);
[[nodiscard]] std::optional<CommitMsg> DecodeCommit(const Bytes& p);
[[nodiscard]] std::optional<CommitTileMsg> DecodeCommitTile(const Bytes& p);
// Lê só o endereço de um quadro COMMIT_TILE já codificado (cabeçalho do quadro incluído), sem tocar
// nos pixels. nullopt = o quadro é de outro tipo.
struct CommitTileAddress {
    uint64_t seq = 0;
    int32_t layer_id = -1;
    int32_t tx = 0;
    int32_t ty = 0;
    uint32_t version = 0;
    TileEncoding encoding = TileEncoding::Empty;
};
[[nodiscard]] std::optional<CommitTileAddress> PeekCommitTile(const Bytes& frame);
// O plano que este quadro faz andar por comando. nullopt = não é um commit de mover.
[[nodiscard]] std::optional<int32_t> PeekCommitMove(const Bytes& frame);
[[nodiscard]] std::optional<RejectedMsg> DecodeRejected(const Bytes& p);
[[nodiscard]] std::optional<LayerOpRequestMsg> DecodeLayerOpRequest(const Bytes& p);
[[nodiscard]] std::optional<LayerOpMsg> DecodeLayerOp(const Bytes& p);
[[nodiscard]] std::optional<LayerOwnerMsg> DecodeLayerOwner(const Bytes& p);
[[nodiscard]] std::optional<LayerOwnersMsg> DecodeLayerOwners(const Bytes& p);
[[nodiscard]] std::optional<CustomTipDataMsg> DecodeCustomTipData(const Bytes& p);

} // namespace Draw::Coop
