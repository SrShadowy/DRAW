#pragma once

// Lado AUTORITATIVO do documento do Draw Coop (Host) — ficha 16 §6/§6b. C++ puro, sem Qt e sem
// rede: recebe mensagens ja decodificadas, aplica no Canvas oficial e devolve o que difundir.

#include "coop_c4_messages.hpp"
#include "coop_edit_messages.hpp"
#include "coop_layer_tree.hpp"
#include "coop_linework_messages.hpp"

#include "../brush/brush_engine.hpp"
#include "../core/canvas/canvas.hpp"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>

namespace Draw::Coop {

inline constexpr uint16_t kHostId = 0;

// Resultado de um commit: o que mudou e as versoes novas dos tiles (para COMMIT/COMMIT_TILE).
struct CommitResult {
    CommitMsg header;
    std::vector<std::pair<int32_t, int32_t>> tiles;   // (tx, ty) da camada header.layer_id
    std::vector<uint32_t> versions;                    // mesma ordem de `tiles`
};

class CoopAuthority {
public:
    explicit CoopAuthority(Canvas& canvas, RoomMode mode = RoomMode::PerLayer);

    // --- Permissoes (§6b) ---------------------------------------------------------------
    [[nodiscard]] RoomMode Mode() const noexcept { return mode_; }
    void SetMode(RoomMode mode) noexcept { mode_ = mode; }
    [[nodiscard]] bool CanEdit(uint16_t peer, int32_t layer_id) const;
    [[nodiscard]] uint16_t OwnerOf(int32_t layer_id) const;
    [[nodiscard]] LayerOwnersMsg OwnersTable() const;
    // Transferencia feita pelo anfitriao. false se a camada nao existe.
    bool Transfer(int32_t layer_id, uint16_t new_owner);

    // --- Tracos remotos ---------------------------------------------------------------
    // nullopt = aceito; senao o motivo da recusa (o resto do traco e ignorado).
    std::optional<RejectedReason> BeginRemoteStroke(uint16_t peer, const StrokeBeginMsg& begin);
    // Tiles tocados por estes pontos (para repintar a tela do Host). Vazio se nao ha traco ativo.
    std::vector<std::pair<int32_t, int32_t>> AddRemotePoints(uint16_t peer, const StrokePointsMsg& points);
    std::optional<CommitResult> EndRemoteStroke(uint16_t peer, uint32_t client_ref);
    [[nodiscard]] bool HasRemoteStroke(uint16_t peer) const;
    // Camada do traco em andamento do peer (-1 se nao ha traco).
    [[nodiscard]] int32_t RemoteStrokeLayer(uint16_t peer) const;

    // --- Traco do proprio anfitriao (pintado pela UI no Canvas oficial) -----------------
    CommitResult CommitLocal(int32_t layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                             const std::unordered_map<uint64_t, TilePtr>* old_tiles = nullptr,
                             CommitKind kind = CommitKind::Stroke);

    // --- C4: Deltas com CAS, Undo cooperativo e papel Espectador ---------------------
    void SetSpectator(uint16_t peer, bool spectator);
    [[nodiscard]] bool IsSpectator(uint16_t peer) const noexcept;
    std::optional<CommitResult> ApplyDeltaSubmit(
        uint16_t peer, const DeltaSubmitMsg& msg, std::optional<RejectedReason>& rejection,
        std::vector<std::pair<int32_t, int32_t>>& conflict_tiles);
    std::optional<CommitResult> ApplyUndoRequest(uint16_t peer, const UndoRequestMsg& request,
                                                 std::optional<RejectedReason>& rejection);
    // Refaz um desfazer: target_seq e o seq do COMMIT de Undo. CAS nas versoes deixadas pelo undo.
    std::optional<CommitResult> ApplyRedoRequest(uint16_t peer, const RedoRequestMsg& request,
                                                 std::optional<RejectedReason>& rejection);

    // --- Camadas ----------------------------------------------------------------------
    std::optional<LayerOpMsg> AddLayer(uint16_t peer, const LayerOpRequestMsg& request,
                                       std::optional<RejectedReason>& rejection);
    // Estrutura (C3a, §6c): aplica o pedido ja decodificado. nullopt = aceito; `created` = pastas
    // novas (dono = `peer`). Depois disso o Host difunde LAYER_TREE.
    std::optional<RejectedReason> EditLayers(uint16_t peer, const LayerEditRequestMsg& request,
                                             std::vector<int32_t>& created);
    // Mescla `layer_id` na de baixo. Devolve o commit da de BAIXO (enviar ANTES da arvore).
    std::optional<CommitResult> MergeDown(uint16_t peer, uint32_t client_ref, int32_t layer_id,
                                          std::optional<RejectedReason>& rejection);
    // Duplica `layer_id`; devolve o id da copia (dono = `peer`). Os pixels vao por ContentCommit
    // DEPOIS da arvore (a camada precisa existir antes dos tiles).
    std::optional<int32_t> Duplicate(uint16_t peer, int32_t layer_id, std::optional<RejectedReason>& rejection);
    CommitResult ContentCommit(uint16_t author, uint32_t client_ref, CommitKind kind, int32_t layer_id);
    // F52: mescla as camadas à mostra (ou achata) numa camada nova, dona = `peer`. Só se `peer` pode
    // editar TODAS as camadas que saem. Devolve o id da nova; os pixels vão por ContentCommit DEPOIS
    // da árvore (como na duplicata).
    std::optional<int32_t> MergeShown(uint16_t peer, bool flatten, std::optional<RejectedReason>& rejection);

    // Linework (C3b): aplica uma operacao vetorial no modelo OFICIAL, aloca o id definitivo e
    // re-rasteriza a area suja. `dirty` volta para o Host difundir os tiles (COMMIT).
    // Aplica a intencao no modelo OFICIAL e devolve a area que precisa ser re-rasterizada.
    // O Host monta e difunde o estado completo (o id e alocado aqui, invariante I1).
    std::optional<RectI> ApplyLineworkOp(uint16_t peer, const LineworkOpRequestMsg& request,
                                          std::optional<RejectedReason>& rejection);
    // Tiles = todos os ativos da camada ∪ os da area suja. Assim um traco removido limpa o tile
    // que ficou vazio (so os tiles ativos nao incluiriam ele).
    CommitResult CommitLineworkArea(uint16_t author, uint32_t client_ref, int32_t layer_id,
                                    const RectI& dirty);
    // Numero de sequencia para uma LAYER_TREE (mesma sequencia dos commits: ordem total).
    [[nodiscard]] uint64_t NextSeq() noexcept { return next_seq_++; }
    [[nodiscard]] uint64_t LastSeq() const noexcept { return next_seq_ - 1; }
    [[nodiscard]] bool CanCreate(uint16_t peer) const noexcept;

    // --- Participantes ----------------------------------------------------------------
    // Fecha o traco em andamento (o que ja foi pintado e commitado) e passa as camadas ao Host.
    struct PeerLeftResult {
        std::optional<CommitResult> flushed;
        std::vector<int32_t> transferred_layers;
    };
    PeerLeftResult PeerLeft(uint16_t peer);

    [[nodiscard]] uint32_t TileVersion(int32_t layer_id, int32_t tx, int32_t ty) const;
    [[nodiscard]] std::vector<TileVersionEntry> VersionsTable() const;

private:
    struct RemoteStroke {
        std::unique_ptr<BrushEngine> engine;
        uint32_t client_ref = 0;
        int32_t layer_id = -1;
        std::set<std::pair<int32_t, int32_t>> touched;
    };

    struct UndoTile {
        int32_t tx = 0;
        int32_t ty = 0;
        TilePtr old_tile;
        uint32_t committed_version = 0;
        uint32_t previous_version = 0;   // versao do conteudo que o desfazer devolve
    };
    struct UndoRecord {
        uint64_t seq = 0;
        uint16_t author = 0;
        int32_t layer_id = -1;
        std::vector<UndoTile> tiles;
    };
    // O tile que o UNDO tirou: sem ele o Host nao teria o que devolver no REDO.
    struct RedoTile {
        int32_t tx = 0;
        int32_t ty = 0;
        TilePtr tile;                  // nullptr = tile vazio
        uint32_t undone_version = 0;   // versao deixada pelo UNDO (CAS do REDO)
    };
    struct RedoRecord {
        uint64_t seq = 0;               // seq do COMMIT de Undo
        uint16_t author = 0;
        int32_t layer_id = -1;
        UndoRecord undone;             // para desfazer o proprio REDO depois
        std::vector<RedoTile> tiles;
    };

    // Sequencia de commits seguidos do mesmo autor num tile: quem a fez pode enviar o proximo
    // delta antes de receber a confirmacao do anterior (ex.: setas do mover).
    struct AuthorRun {
        uint16_t author = 0;
        uint32_t first_version = 0;
    };
    std::map<std::tuple<int32_t, int32_t, int32_t>, AuthorRun> author_runs_;

    CommitResult MakeCommit(uint16_t author, uint32_t client_ref, CommitKind kind, int32_t layer_id,
                            const std::vector<std::pair<int32_t, int32_t>>& tiles);
    void RestampPreviousUndo(const UndoRecord& undone, const CommitResult& restored);
    // UNDO/REDO mudam a versao do tile: os redos ainda pendentes passam a esperar a nova versao.
    void RestampPendingRedos(int32_t layer_id,
                             const std::vector<std::pair<int32_t, int32_t>>& coords,
                             const std::vector<uint32_t>& new_versions,
                             const RedoRecord* skip);
    void RecordUndo(const CommitResult& result, const std::unordered_map<uint64_t, TilePtr>& old_tiles);
    [[nodiscard]] bool LayerEditable(int32_t layer_id) const;
    void CollectDirty(RemoteStroke& stroke, std::vector<std::pair<int32_t, int32_t>>& out);

    Canvas& canvas_;
    RoomMode mode_;
    uint64_t next_seq_ = 1;
    std::map<int32_t, uint16_t> owners_;                        // layer_id -> dono
    std::set<uint16_t> spectators_;                             // peers somente-leitura (C4)
    std::map<std::tuple<int32_t, int32_t, int32_t>, uint32_t> versions_;   // (layer, tx, ty)
    std::map<uint16_t, RemoteStroke> strokes_;                  // traco em andamento por peer
    std::deque<UndoRecord> undo_history_;                       // ultimos commits desfaziveis (C4)
    std::deque<RedoRecord> redo_history_;                       // desfazeres ainda refaziveis (C4)
};

} // namespace Draw::Coop
