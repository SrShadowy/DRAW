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
// Desfazer da sala: cada participante tem a própria cota de commits desfazíveis (o traço de um não
// tira da fila o de outro), e o total de ladrilhos guardados para desfazer tem teto (256 KiB por
// ladrilho; 1024 = 256 MiB). Quem estoura o teto é quem mais guarda.
inline constexpr size_t kMaxUndoRecordsPerAuthor = 64;
inline constexpr size_t kDefaultUndoTileBudget = 1024;   // vale também, à parte, para o refazer
// Até onde o pedido de um convidado faz o documento crescer. Camadas: a sala inteira. Duplicar: o que
// as camadas dele somam com a cópia — 1 GiB (4096 ladrilhos) ou, em folha grande, tantas folhas cheias.
inline constexpr size_t kMaxGuestLayerCount = 1024;
inline constexpr size_t kDefaultGuestCopyTiles = 4096;
inline constexpr size_t kGuestCopySheets = 8;

// Resultado de um commit: o que mudou e as versoes novas dos tiles (para COMMIT/COMMIT_TILE).
struct CommitResult {
    CommitMsg header;
    std::vector<std::pair<int32_t, int32_t>> tiles;   // (tx, ty) da camada header.layer_id
    std::vector<uint32_t> versions;                    // mesma ordem de `tiles`
    // Mesma ordem de `tiles` (ou vazio): o conteúdo de antes do commit, quando TODOS os
    // participantes têm exatamente esse conteúdo — aí o ladrilho pode ir só como diferença.
    // nullptr = não se sabe, ou o ladrilho não existia: vai inteiro.
    std::vector<TilePtr> previous;
    // Mesma ordem (ou vazio): 1 = o conteúdo novo é exatamente o que o convidado que fez a edição
    // já tem (a prévia dele, ou os bytes que ele mandou). Para ele basta uma confirmação com o CRC.
    std::vector<uint8_t> author_has;
};

// Marca do começo de um traço. Um commit no ladrilho ou um documento enviado depois dela muda o
// que os participantes têm, e o retrato que o traço guardou deixa de servir de base da diferença.
struct StrokeBase {
    uint64_t seq = 0;
    uint64_t document_epoch = 0;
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
    // `first` e `count`: só uma parte do lote, para quem o pinta em fatias.
    std::vector<std::pair<int32_t, int32_t>> AddRemotePoints(uint16_t peer, const StrokePointsMsg& points,
                                                             size_t first = 0, size_t count = SIZE_MAX);
    // Antes do EndRemoteStroke: mais um carimbo do fim do traço (o que o estabilizador ainda segurava).
    // false = não falta nenhum. Sem isto o EndRemoteStroke solta todos de uma vez.
    bool StepRemoteStrokeEnd(uint16_t peer, uint32_t client_ref, std::vector<std::pair<int32_t, int32_t>>& dirty);
    std::optional<CommitResult> EndRemoteStroke(uint16_t peer, uint32_t client_ref);
    [[nodiscard]] bool HasRemoteStroke(uint16_t peer) const;
    // Camada do traco em andamento do peer (-1 se nao ha traco).
    [[nodiscard]] int32_t RemoteStrokeLayer(uint16_t peer) const;

    // --- Traco do proprio anfitriao (pintado pela UI no Canvas oficial) -----------------
    // `base` (só traço): a marca tirada quando o traço começou, para o commit poder ir como
    // diferença; sem ela os ladrilhos vão inteiros.
    CommitResult CommitLocal(int32_t layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                             const std::unordered_map<uint64_t, TilePtr>* old_tiles = nullptr,
                             CommitKind kind = CommitKind::Stroke, const StrokeBase* base = nullptr,
                             const MaskChange& mask = {});
    [[nodiscard]] StrokeBase BaseNow() const noexcept { return {next_seq_ - 1, document_epoch_}; }
    // O Host mandou o documento (ou ladrilhos avulsos) a alguém com o que estava pintado na hora,
    // inclusive traços ainda abertos: esses traços não podem mais ir como diferença.
    void NoteDocumentSent() noexcept { ++document_epoch_; }
    // Há um traço em andamento nesta camada (de convidado ou do anfitrião)? O documento daqui tem
    // então tinta que os outros ainda não receberam.
    [[nodiscard]] bool HasOpenStroke(int32_t layer_id) const;
    // Ladrilhos que o traço do próprio anfitrião já pintou (nullptr = não há traço em andamento).
    void SetHostLiveStroke(int32_t layer_id, const std::unordered_map<uint64_t, TilePtr>* tiles) noexcept {
        host_live_layer_ = layer_id;
        host_live_tiles_ = tiles;
    }

    // --- C4: Deltas com CAS, Undo cooperativo e papel Espectador ---------------------
    void SetSpectator(uint16_t peer, bool spectator);
    [[nodiscard]] bool IsSpectator(uint16_t peer) const noexcept;
    std::optional<CommitResult> ApplyDeltaSubmit(
        uint16_t peer, const DeltaSubmitMsg& msg, std::optional<RejectedReason>& rejection,
        std::vector<std::pair<int32_t, int32_t>>& conflict_tiles);
    // Mover por comando (coop_authority_move.cpp). O do anfitrião já andou na tela: nullopt = outro mexeu no
    // plano desde `stamp` (ou está riscando nele) e o gesto precisa ir pelos ladrilhos.
    std::optional<CommitResult> CommitLocalMove(int32_t plane, const SparseGrid& before, PlaneMove move,
                                                uint64_t stamp);
    std::optional<CommitResult> ApplyMove(uint16_t peer, uint32_t client_ref, int32_t plane, PlaneMove move,
                                          std::optional<RejectedReason>& rejection);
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
    // `mask_commit`: a de baixo tinha máscara, e a mescla a uniu aos pixels (enviar logo depois).
    std::optional<CommitResult> MergeDown(uint16_t peer, uint32_t client_ref, int32_t layer_id,
                                          std::optional<RejectedReason>& rejection,
                                          std::optional<CommitResult>* mask_commit = nullptr);
    // Duplica `layer_id`; devolve o id da copia (dono = `peer`). Os pixels vao por ContentCommit
    // DEPOIS da arvore (a camada precisa existir antes dos tiles); com máscara, mais um dela.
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

    // F44d: o documento vai mudar de tamanho. CloseRemoteStrokes ANTES (o que já foi pintado fica);
    // RestartDocument DEPOIS: versões, desfazer e refazer apontavam para os ladrilhos antigos.
    // Donos, espectadores e modo da sala continuam.
    void CloseRemoteStrokes();
    void RestartDocument();

    // Teto de ladrilhos guardados para desfazer (os testes usam um teto pequeno).
    void SetUndoTileBudget(size_t tiles) noexcept { undo_tile_budget_ = tiles; }
    void SetGuestCopyTiles(size_t tiles) noexcept { guest_copy_tiles_ = tiles; }

    [[nodiscard]] uint32_t TileVersion(int32_t layer_id, int32_t tx, int32_t ty) const;
    [[nodiscard]] std::vector<TileVersionEntry> VersionsTable() const;

private:
    struct RemoteStroke {
        std::unique_ptr<BrushEngine> engine;
        uint32_t client_ref = 0;
        int32_t layer_id = -1;
        std::set<std::pair<int32_t, int32_t>> touched;
        StrokeBase base;   // tirada no BEGIN
        // F41f: cópias da simetria, um motor por cópia (o motor guarda o estado de um traço só).
        StrokeCopies copies;
        std::vector<std::unique_ptr<BrushEngine>> copy_engines;
        // Com cópias: o retrato de cada ladrilho ANTES do gesto inteiro. Fica o primeiro que
        // aparece, colhido na ordem em que os motores pintam (o original e depois cada cópia).
        std::unordered_map<uint64_t, TilePtr> gesture_old_tiles;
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
        MaskChange mask;   // F25: o commit também mudou o estado da máscara
        PlaneMove move;    // andou por comando sem perder nada: `tiles` só tem as versões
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
    [[nodiscard]] std::pair<int32_t, int32_t> SheetTiles() const noexcept;
    [[nodiscard]] bool CommittedSince(int32_t plane, uint64_t seq) const;
    // Desloca o plano oficial e faz o commit dele.
    CommitResult ShiftPlane(uint16_t author, uint32_t client_ref, CommitKind kind, int32_t plane, PlaneMove move);
    CommitResult CommitShift(uint16_t author, uint32_t client_ref, CommitKind kind, int32_t plane, PlaneMove move,
                             const SparseGrid& before, const ShiftResult& shift);
    // Andar com o plano inteiro só serve se não há tinta fora dos ladrilhos do mover; com tinta nova em
    // outro lugar (de outro participante), voltam só os ladrilhos dele, pelos pixels.
    CommitResult ShiftBack(const UndoRecord& record, uint32_t client_ref, CommitKind kind, PlaneMove move);
    CommitResult UndoMove(std::deque<UndoRecord>::iterator it, uint32_t client_ref);
    CommitResult RedoMove(std::deque<RedoRecord>::iterator it, uint32_t client_ref);
    void RestampPreviousUndo(const UndoRecord& undone, const CommitResult& restored);
    // UNDO/REDO mudam a versao do tile: os redos ainda pendentes passam a esperar a nova versao.
    void RestampPendingRedos(int32_t layer_id,
                             const std::vector<std::pair<int32_t, int32_t>>& coords,
                             const std::vector<uint32_t>& new_versions,
                             const RedoRecord* skip);
    // Nenhum commit neste ladrilho desde `base_seq` e nenhum outro traço aberto por cima dele?
    [[nodiscard]] bool Undisturbed(int32_t layer_id, std::pair<int32_t, int32_t> tile, uint64_t base_seq) const;
    // Para cada ladrilho de `tiles`: o retrato de `old_tiles`, se é o que todos os participantes
    // têm (nenhum commit nele desde `base`, nenhum outro traço aberto por cima, nenhum documento
    // enviado desde então); senão nullptr. Chamar ANTES do MakeCommit do próprio traço.
    [[nodiscard]] std::vector<TilePtr> SharedPrevious(
        int32_t layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
        const std::unordered_map<uint64_t, TilePtr>& old_tiles, const StrokeBase& base) const;
    // `tile` (a diferença já descomprimida) vira o conteúdo novo. false = nenhuma base daqui fecha com o CRC.
    [[nodiscard]] bool ResolveDeltaDiff(int32_t plane, const DeltaTileEntry& entry, TilePtr& tile) const;
    void RecordUndo(const CommitResult& result, const std::unordered_map<uint64_t, TilePtr>& old_tiles,
                    const MaskChange& mask = {});
    // Guarda o registro e tira os que passam da cota do autor ou do teto de ladrilhos.
    void PushUndoRecord(UndoRecord record);
    void PushRedoRecord(RedoRecord record);
    [[nodiscard]] static size_t HeldTiles(const UndoRecord& record);
    // Cabe na sala o que `peer` pede para criar? `copied`: a camada que ele quer duplicar.
    [[nodiscard]] bool HasRoomFor(uint16_t peer, size_t new_layers, const Layer* copied = nullptr) const;
    // Camada de pintura e, no plano da máscara, com máscara (ou o pedido é o que a cria).
    [[nodiscard]] bool LayerEditable(int32_t plane, bool changes_mask = false) const;
    [[nodiscard]] bool MaskChangeFits(int32_t plane, const MaskChange& change,
                                      const std::vector<std::pair<int32_t, int32_t>>& tiles) const;
    CommitResult DiscardMaskStroke(uint16_t peer, uint32_t client_ref, int32_t plane, Layer& layer,
                                   const std::vector<std::pair<int32_t, int32_t>>& tiles);
    // O que o último passo de `engine` (o original ou uma cópia de `stroke`) pintou.
    void CollectDirty(RemoteStroke& stroke, const BrushEngine& engine,
                      std::vector<std::pair<int32_t, int32_t>>& out);

    Canvas& canvas_;
    RoomMode mode_;
    uint64_t next_seq_ = 1;
    std::map<int32_t, uint16_t> owners_;                        // layer_id -> dono
    std::set<uint16_t> spectators_;                             // peers somente-leitura (C4)
    std::map<std::tuple<int32_t, int32_t, int32_t>, uint32_t> versions_;   // (layer, tx, ty)
    std::map<std::tuple<int32_t, int32_t, int32_t>, uint64_t> last_commit_seq_;   // seq do último commit
    uint64_t document_epoch_ = 0;
    int32_t host_live_layer_ = -1;
    const std::unordered_map<uint64_t, TilePtr>* host_live_tiles_ = nullptr;
    std::map<uint16_t, RemoteStroke> strokes_;                  // traco em andamento por peer
    std::deque<UndoRecord> undo_history_;                       // ultimos commits desfaziveis (C4)
    size_t undo_tile_budget_ = kDefaultUndoTileBudget;
    size_t guest_copy_tiles_ = kDefaultGuestCopyTiles;
    std::deque<RedoRecord> redo_history_;                       // desfazeres ainda refaziveis (C4)
};

} // namespace Draw::Coop
