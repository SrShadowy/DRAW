#pragma once

// Lado REPLICA do documento do Draw Coop (convidado) — ficha 16 §5/§6/§6b. C++ puro, sem Qt.
// Aplica o que o Host decidiu: commits de tiles (atomicos), camadas novas, donos e modo.

#include "coop_history_requests.hpp"
#include "coop_undo_units.hpp"
#include "coop_edit_messages.hpp"
#include "coop_layer_tree.hpp"
#include "coop_linework_messages.hpp"

#include "../core/canvas/canvas.hpp"
#include "../core/tiles/tile.hpp"

#include <deque>
#include <map>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace Draw::Coop {

struct AppliedCommit {
    CommitMsg header;
    std::vector<std::pair<int32_t, int32_t>> tiles;   // para repintar
    // Ladrilhos que vieram como diferença ou confirmação e não bateram com o CRC do Host (a base
    // daqui não era a dele): ficaram como estavam e precisam ser pedidos de novo.
    std::vector<std::pair<int32_t, int32_t>> missing;
};

class CoopReplica {
public:
    CoopReplica(Canvas& canvas, uint16_t my_peer_id, uint64_t base_seq = 0);

    // --- Permissoes (mesmas regras do Host, vistas por este participante) -------------
    void SetMode(RoomMode mode) noexcept { mode_ = mode; }
    [[nodiscard]] RoomMode Mode() const noexcept { return mode_; }
    void SetOwners(const LayerOwnersMsg& table);
    void SetOwner(const LayerOwnerMsg& owner);
    [[nodiscard]] LayerOwnersMsg Owners() const;
    [[nodiscard]] uint16_t OwnerOf(int32_t layer_id) const;
    [[nodiscard]] bool CanEdit(int32_t layer_id) const;
    // Diagnostico e testes: ultimo seq aplicado (inicializado com base_seq do snapshot).
    [[nodiscard]] uint64_t LastSeq() const noexcept { return last_seq_; }
    [[nodiscard]] uint16_t MyId() const noexcept { return my_id_; }
    void SetSpectator(bool spectator) noexcept { spectator_ = spectator; }
    [[nodiscard]] bool IsSpectator() const noexcept { return spectator_; }
    [[nodiscard]] uint32_t TileVersion(int32_t layer_id, int32_t tx, int32_t ty) const;
    void SetTileVersion(int32_t layer_id, int32_t tx, int32_t ty, uint32_t version) {
        official_tiles_[{layer_id, tx, ty}] = {version, std::nullopt};
    }
    // C4/F39d: meus commits desfazíveis e refazíveis, agrupados por gesto (CoopUndoUnits).
    // Só com o último gesto inteiro confirmado (todas as camadas dele).
    [[nodiscard]] bool HasOwnUndo() const noexcept { return own_undo_.LastComplete(); }
    [[nodiscard]] bool HasOwnRedo() const noexcept { return own_redo_.LastComplete(); }
    // Antes de enviar: o commit de `client_ref` entra no gesto do pedido anterior (join_previous).
    void TagUndoRef(uint32_t client_ref, bool join_previous, const CoopUndoUnits::Step& step) {
        own_undo_.Tag(client_ref, join_previous, step.name, step.layer_id);
    }
    // F14: o Ctrl+Z e o Ctrl+Y (coop_replica_history.cpp). Ask* escolhe o gesto mais novo, mesmo a
    // caminho (false = não há); TakeReadyRequest entrega os que já podem sair, na ordem das teclas.
    [[nodiscard]] bool AskUndo();
    [[nodiscard]] bool AskRedo();
    [[nodiscard]] std::optional<CoopHistoryRequests::Ready> TakeReadyRequest();
    void TagRequest(uint32_t client_ref, bool join_previous, const CoopHistoryRequests::Ready& ready, uint64_t seq);
    [[nodiscard]] size_t WaitingRequests() const noexcept { return requests_.Groups().size(); }
    void DropWaitingRequests() { requests_.DropWaiting(); }
    // O Host recusou o pedido `client_ref`: nenhum gesto fica à espera do commit dele.
    void ForgetRequest(uint32_t client_ref, RejectedReason reason);
    [[nodiscard]] SessionHistory OwnHistory() const;

    // --- Commits ----------------------------------------------------------------------
    // false = mensagem incoerente (protocolo violado): a sessao deve encerrar.
    // Commit sem tiles e aplicado na hora (retorno em `applied`).
    [[nodiscard]] bool BeginCommit(const CommitMsg& commit, std::optional<AppliedCommit>& applied);
    [[nodiscard]] bool AddCommitTile(const CommitTileMsg& tile, std::optional<AppliedCommit>& applied);

    // --- Camadas ----------------------------------------------------------------------
    // Cria a camada com o id ALOCADO pelo Host. A camada ativa so muda se o autor for eu.
    [[nodiscard]] bool ApplyLayerOp(const LayerOpMsg& op);
    // Estrutura oficial (C3a): ajusta o canvas a ela. false = fora de ordem ou incoerente.
    [[nodiscard]] bool ApplyLayerTree(const LayerTreeMsg& tree);
    // Linework (C3b): aplica a operacao no MODELO sem rasterizar (tiles vem no COMMIT, seq maior).
    [[nodiscard]] bool ApplyLineworkOp(const LineworkOpMsg& op);
    // Um pedaço do estado (LineworkStateJoiner). Fica aqui para recomeçar vazio com o documento recarregado.
    [[nodiscard]] bool GatherLineworkState(const Bytes& part, std::optional<LineworkOpMsg>& whole) {
        return linework_parts_.Add(part, whole);
    }

    // --- Previa do meu traco ----------------------------------------------------------
    // Traco local EM ANDAMENTO. `live_old_tiles` = BrushEngine::StrokeOldTiles() do motor que
    // pinta a previa; precisa viver ate RememberPending (fim do traco).
    void BeginLocalStroke(uint32_t client_ref, int32_t layer_id,
                          const std::unordered_map<uint64_t, TilePtr>* live_old_tiles);
    // Guarda os tiles de ANTES do meu traco para desfazer a previa se o Host recusar. `mask`: a
    // edição também mudou o estado da máscara (F25).
    void RememberPending(uint32_t client_ref, int32_t layer_id,
                         const std::unordered_map<uint64_t, TilePtr>& old_tiles, const MaskChange& mask = {});
    // O conteúdo de antes de uma edição, se é com certeza o que o Host tem: só então ela pode ir como
    // diferença. nullptr = vai inteira. Chamar ANTES do RememberPending dela.
    [[nodiscard]] const Tile* DeltaBase(int32_t plane, int32_t tx, int32_t ty,
                                        const std::unordered_map<uint64_t, TilePtr>& old_tiles) const;
    // Um commit mudou pixels deste plano depois do número `seq` (LastSeq)?
    [[nodiscard]] bool WrittenSince(int32_t plane, uint64_t seq) const;
    void ForgetPending(uint32_t client_ref);
    // Tenho tinta nesta camada que o Host ainda não confirmou?
    [[nodiscard]] bool HasPendingOn(int32_t layer_id) const;
    // A edição pendente `client_ref` mudou o estado da máscara da camada?
    [[nodiscard]] bool PendingChangesMask(uint32_t client_ref) const;
    // Restaura os tiles de antes; devolve os tiles para repintar.
    std::vector<std::pair<int32_t, int32_t>> RollbackPending(uint32_t client_ref);

private:
    struct PendingCommit {
        CommitMsg header;
        std::vector<std::pair<int32_t, int32_t>> coords;
        std::vector<TilePtr> tiles;   // nullptr = tile removido (Empty)
        std::vector<TilePtr> wet_tiles;   // F21h: umidade oficial de cada tile (nullptr = seco)
        std::vector<uint32_t> versions;
        // Protocolo 9: `tiles[i]` é só a diferença para o conteúdo oficial anterior (ZlibXor), e o
        // CRC que o conteúdo novo precisa ter.
        std::vector<TileEncoding> encodings;
        std::vector<uint32_t> content_crcs;
    };
    // Meu traco ainda nao confirmado pelo Host. `old_tiles` e a BASE OFICIAL de cada tile que a
    // previa tocou: comeca com os tiles de antes do traco e e atualizada quando um commit anterior
    // chega depois (rebase) — assim desfazer ou confirmar sempre volta ao estado do Host.
    struct PendingStroke {
        int32_t layer_id = -1;
        std::unordered_map<uint64_t, TilePtr> old_tiles;
        const std::unordered_map<uint64_t, TilePtr>* live_old_tiles = nullptr;   // em andamento
        // O conteúdo que saiu daqui (a prévia pronta, ou os ladrilhos do delta), dividido com a
        // camada: quando o Host só confirma (`Same`), é este o conteúdo oficial.
        std::unordered_map<uint64_t, TilePtr> submitted;
        MaskChange mask;   // `before` é o estado OFICIAL e segue os commits, como `old_tiles`
        [[nodiscard]] bool Touches(uint64_t key) const;
    };

    AppliedCommit Apply(PendingCommit& commit);
    // Estado oficial da máscara: vai para a camada ou, com uma mudança minha ainda a caminho, vira o
    // `before` dela (coop_replica_pending.cpp).
    void AdoptMaskState(Layer& layer, int32_t plane, MaskState state);
    // Resolve o ladrilho `i` do commit para o conteúdo oficial. false = não fechou com o CRC.
    [[nodiscard]] bool ResolveTile(PendingCommit& commit, size_t i, const PendingStroke* confirmed,
                                   const Layer& layer) const;
    // Um traco meu ainda pendente pintou este tile? Entao o commit vira a nova base dele e o tile
    // local (oficial anterior + minha previa) fica: sobrescrever apagaria a previa sob a caneta.
    [[nodiscard]] bool RebaseIfPreviewed(int32_t layer_id, uint64_t key, const TilePtr& official);
    // O conteúdo OFICIAL do ladrilho antes do commit que está sendo aplicado: a base do meu traço
    // mais antigo que ainda o cobre com prévia (`confirmed` é o que o commit acabou de confirmar),
    // ou o próprio ladrilho quando não há prévia minha nele. nullptr = ladrilho vazio.
    [[nodiscard]] TilePtr OfficialBase(const PendingStroke* confirmed, const Layer& layer, int32_t plane,
                                       uint64_t key) const;
    // O plano inteiro como o Host o tem: o daqui, sem o que ainda é só prévia minha.
    [[nodiscard]] SparseGrid OfficialPlane(const PendingStroke* confirmed, const Layer& layer, int32_t plane) const;
    // O plano inteiro andou por comando (coop_replica_move.cpp). Sem fechar com o CRC (uma ferramenta
    // aberta aqui deixou o plano diferente do oficial), nada muda e a folha toda vai para `result.missing`.
    void ApplyMove(const CommitMsg& commit, const PendingStroke* confirmed, Layer& layer, AppliedCommit& result);
    void WriteTile(SparseGrid& grid, int32_t tx, int32_t ty, const TilePtr& tile);
    [[nodiscard]] static bool DecodeCommitPayload(TileEncoding encoding, const Bytes& data, TilePtr& out);
    void UndoLeftovers(const PendingStroke& confirmed, const PendingCommit& commit,
                       std::vector<std::pair<int32_t, int32_t>>& repaint);
    [[nodiscard]] size_t MaxTilesPerCommit() const noexcept;
    [[nodiscard]] bool TileInCanvas(int32_t tx, int32_t ty) const noexcept;

    Canvas& canvas_;
    uint16_t my_id_;
    RoomMode mode_ = RoomMode::PerLayer;
    bool spectator_ = false;
    std::map<int32_t, uint16_t> owners_;
    // O último commit em cada ladrilho: a versão e o CRC do conteúdo (sem CRC = o do documento recebido).
    struct OfficialTile {
        uint32_t version = 0;
        std::optional<uint32_t> crc;
    };
    std::map<std::tuple<int32_t, int32_t, int32_t>, OfficialTile> official_tiles_;
    std::map<int32_t, uint64_t> written_seq_;   // por plano: o último commit que mudou pixels aqui
    std::optional<PendingCommit> pending_commit_;
    LineworkStateJoiner linework_parts_;
    uint64_t last_seq_ = 0;
    std::map<uint32_t, PendingStroke> pending_strokes_;
    CoopUndoUnits own_undo_;
    CoopUndoUnits own_redo_;
    CoopHistoryRequests requests_;
};

} // namespace Draw::Coop
