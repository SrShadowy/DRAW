#pragma once

#include "coop_connection.hpp"
#include "coop_reliable.hpp"
#include "coop_replica.hpp"
#include "coop_session.hpp"

#include <QElapsedTimer>
#include <QTimer>
#include <QUrl>
#include <chrono>
#include <deque>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Draw::Coop {

struct ClientConfig {
    QString host;
    uint16_t port = kDefaultPort;
    QString room_id;   // convite de sala online; preenchido, `host` e `port` não contam
    QUrl room_server;  // só com `room_id`
    std::string nick;
    std::string password;
    std::string app_version = kCoopAppVersion;
    SessionTimeouts timeouts;
    ResendLimits resend;   // teto da fila de ações ainda não confirmadas pelo Host (F35)
};

// Participante que entra numa sala (ficha 16 §4): handshake, recebe o snapshot e a presenca.
class CoopClient final : public CoopSession {
    Q_OBJECT
public:
    explicit CoopClient(QObject* parent = nullptr);
    ~CoopClient() override;

    // Assincrono: termina em joined() ou ended(motivo).
    void Connect(const ClientConfig& config);

    [[nodiscard]] bool IsHost() const noexcept override { return false; }
    [[nodiscard]] bool IsActive() const noexcept override { return stage_ == Stage::Ready; }
    [[nodiscard]] std::vector<PeerInfo> Peers() const override { return peers_; }
    [[nodiscard]] uint16_t LocalPeerId() const noexcept override { return my_id_; }
    [[nodiscard]] const std::string& RoomName() const noexcept { return room_name_; }
    [[nodiscard]] uint64_t LastAppliedSeq() const noexcept {
        return replica_ ? replica_->LastSeq() : 0;
    }
    void SendLocalCursor(const CursorMsg& cursor) override;
    void Leave() override;

    // Diagnostico e testes: quantas vezes um commit não fechou com o CRC e os ladrilhos foram pedidos
    // de novo, e quantas vezes a conferência periódica pediu a camada inteira.
    [[nodiscard]] size_t DiffResyncRequests() const noexcept { return diff_resync_requests_; }
    // Idem: os ladrilhos das edições que saíram daqui (balde, mover, filtros), inteiros ou como diferença.
    struct DeltaCounters {
        size_t full_tiles = 0;
        size_t diff_tiles = 0;
        size_t pixel_bytes = 0;
    };
    [[nodiscard]] DeltaCounters SentDeltas() const noexcept { return delta_counters_; }
    [[nodiscard]] size_t ChecksumResyncRequests() const noexcept { return checksum_resync_requests_; }
    [[nodiscard]] std::shared_ptr<Canvas> Document() const override { return document_; }
    [[nodiscard]] RoomMode Mode() const noexcept override;
    [[nodiscard]] bool CanEditLayer(int32_t layer_id) const override;
    [[nodiscard]] uint16_t OwnerOf(int32_t layer_id) const override;
    uint32_t BeginLocalStroke(int32_t layer_id, const BrushParams& params, Color32 color,
                              const StrokePoint& first, const StrokeCopies& copies = {}) override;
    void AddLocalPoint(uint32_t client_ref, const StrokePoint& point) override;
    void TrackLocalStroke(uint32_t client_ref, int32_t layer_id, const OldTiles* live_old_tiles) override;
    void EndLocalStroke(uint32_t client_ref, int32_t layer_id, const OldTiles& old_tiles,
                        bool join_previous = false) override;
    void RequestAddLayer(const std::string& name, int32_t above_layer_id,
                         LayerType type = LayerType::Raster) override;
    [[nodiscard]] std::optional<RejectedReason> CheckLocalLayerEdits() const override;
    void RevertLocalLayerEdits() override;
    void PublishLocalLayerEdits() override;
    void RequestMergeDown(int32_t layer_id) override;
    void RequestDuplicate(int32_t layer_id) override;
    void RequestMergeShown(bool flatten) override;
    void PublishLocalLineworkEdits(int32_t layer_id, const std::vector<LineworkDelta>& deltas) override;
    void SubmitDelta(int32_t layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                     const OldTiles& old_tiles, bool join_previous = false, const MaskChange& mask = {}) override;
    [[nodiscard]] uint64_t EditStamp() const override;
    MoveSent SubmitMove(const MoveBase& base, PlaneMove move) override;
    bool RequestUndo() override;
    [[nodiscard]] bool CanUndoInSession() const override;
    [[nodiscard]] bool CanRedoInSession() const override;
    [[nodiscard]] SessionHistory OwnHistory() const override;
    bool RequestRedo() override;
    [[nodiscard]] bool IsSpectator() const override;

    // --- Retomar depois de queda (F35, coop_client_resume.cpp) --------------------------------
    // A conexão caiu e a sessão está tentando voltar. O documento local continua editável: o que
    // for feito vai para a fila e é reenviado, em ordem, quando a conexão voltar.
    [[nodiscard]] bool IsReconnecting() const noexcept { return resuming_; }
    // Ações locais que o Host ainda não começou a receber, com os Ctrl+Z à espera do gesto deles.
    [[nodiscard]] size_t QueuedActions() const noexcept;
    // Diagnóstico e testes: quadros confiáveis ainda não confirmados pelo Host.
    [[nodiscard]] size_t PendingResendFrames() const noexcept { return outbox_.PendingFrames(); }
    // Testes: corta a conexão como uma queda de rede (sem Bye, sem esvaziar a fila de saída).
    void DebugDropConnection();

signals:
    // Documento da sala (.draw em memoria, CRC conferido). A UI carrega via DrawIO::LoadFromBuffer.
    void snapshotReceived(const std::vector<uint8_t>& draw_bytes);
    void joined();

private:
    // Reconnecting: sem conexão, esperando a próxima tentativa (os estágios de handshake se repetem
    // a cada tentativa, com `resuming_` ligado).
    enum class Stage { Idle, Connecting, AwaitChallenge, AwaitWelcome, AwaitSnapshot, Snapshot, Ready,
                       Reconnecting, Ended };

    void OnConnected();
    void OnFrame(const Frame& frame);
    void HandleChallenge(const Frame& frame);
    void HandleWelcome(const Frame& frame);
    void HandleSnapshotBegin(const Frame& frame);
    void HandleSnapshotChunk(const Frame& frame);
    void HandleSnapshotEnd();
    void HandlePeerJoined(const Frame& frame);
    void HandlePeerLeft(const Frame& frame);
    void HandleReject(const Frame& frame);
    void HandlePong(const Frame& frame);
    // Edicao (coop_client_edit.cpp). false = mensagem desconhecida.
    bool HandleEditFrame(const Frame& frame);
    void HandleCommit(const Frame& frame);
    void HandleCommitTile(const Frame& frame);
    void HandleLayerOp(const Frame& frame);
    void HandleRejected(const Frame& frame);
    // F14: manda os Ctrl+Z e Ctrl+Y que esperavam a confirmação do gesto deles.
    void SendReadyHistoryRequests();
    void HandleLayerTree(const Frame& frame);
    void HandleLineworkOp(const Frame& frame);
    void HandleRemoteStrokeBegin(const Frame& frame);
    void HandleRemoteStrokePoints(const Frame& frame);
    void HandleRemoteStrokeEnd(const Frame& frame);
    void HandleLayerChecksum(const Frame& frame);
    [[nodiscard]] bool HasTimeForChecksum();
    // Diferenca entre a ultima arvore oficial (ou ja enviada) e o documento agora.
    [[nodiscard]] LayerEditRequestMsg PendingLayerEdits() const;
    [[nodiscard]] CanEditFn MyPermissions() const;
    void RecordCommitLatency(const AppliedCommit& applied);
    // Um commit acabou de ser aplicado na réplica: latência, prévia remota, repintura e, se uma
    // diferença não fechou com o CRC, o pedido da camada inteira.
    void OnCommitApplied(const AppliedCommit& applied);
    void SendPingProbe();
    // Lote de StrokePoints: a ordem (inclusive os tiques do catch-up) e FIFO e o fim do traco
    // sempre descarrega antes de enviar STROKE_END.
    void FlushStrokeBatch();
    void DiscardStrokeBatch();
    void OnHeartbeat();
    void Fail(const QString& reason);
    // Retomada (coop_client_resume.cpp)
    // Há documento e sessão viva: conectado, ou caído e tentando voltar. Vale para aceitar edições.
    [[nodiscard]] bool SessionAlive() const noexcept {
        return replica_ != nullptr && !document_replaced_ && (stage_ == Stage::Ready || resuming_);
    }
    void OpenConnection();
    // A conexão acabou sem a sala recusar: tenta voltar se der; senão encerra com `final_reason`.
    void OnLinkLost(const QString& final_reason);
    void TryReconnect();
    void HandleResumed(const Frame& frame);
    void HandleAck(const Frame& frame);
    // F44d: o anfitrião mudou o tamanho do canvas. O que estava na fila era do documento antigo.
    void HandleDocumentReset();
    void DropReplacedDocument();
    void HandlePeerLink(const Frame& frame);
    // Envia um quadro do fluxo confiável: entra na fila de reenvio e sai agora se houver conexão.
    void SendReliable(MsgType type, const Bytes& payload);
    // Marca o começo de uma ação local (um pedido ao Host), para contar o que está na fila.
    void MarkAction();
    void ResendPending();
    void ScheduleAck();
    void SendAck();
    // Novo fluxo com o Host (documento inteiro a caminho): nada do que foi recebido antes conta.
    void ResetIncomingStream() noexcept;
    // O documento vai ser trocado: fecha o traço em andamento para o Host não ficar esperando o fim.
    void CloseOpenStroke();
    [[nodiscard]] bool LoadSnapshotIntoSession();

    ClientConfig config_;
    std::unique_ptr<CoopConnection> conn_;
    QTimer heartbeat_;
    QTimer stroke_batch_timer_;
    std::vector<StrokePoint> stroke_batch_;
    uint32_t stroke_batch_ref_ = 0;
    Stage stage_ = Stage::Idle;
    std::unique_ptr<PakeExchange> pake_;   // só durante a entrada
    uint16_t my_id_ = 0;
    std::string room_name_;
    std::vector<PeerInfo> peers_;
    Bytes snapshot_;
    uint64_t snapshot_expected_ = 0;
    uint32_t snapshot_crc_ = 0;
    uint64_t snapshot_base_seq_ = 0;
    SheetOrigin snapshot_origin_;   // a do documento que está chegando
    SheetOrigin sheet_origin_;      // a do que está aberto
    uint64_t ping_token_ = 0;
    uint64_t pending_ping_token_ = 0;
    QElapsedTimer ping_rtt_timer_;
    bool awaiting_pong_ = false;
    bool net_degraded_ = false;
    bool intentional_leave_ = false;
    int last_snapshot_percent_ = -1;
    int last_rtt_ms_ = -1;
    int last_sync_ms_ = -1;
    DeltaCounters delta_counters_;
    size_t diff_resync_requests_ = 0;   // diagnostico: commits que não fecharam com o CRC
    double checksum_debt_ms_ = 0.0;     // tempo gasto em conferências e ainda não pago
    QElapsedTimer checksum_clock_;      // desde o último acerto da dívida
    size_t checksum_resync_requests_ = 0;   // diagnostico: camadas pedidas pela conferência periódica
    std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> stroke_end_times_;
    std::shared_ptr<Canvas> document_;
    std::unique_ptr<CoopReplica> replica_;
    uint32_t next_ref_ = 0;
    // Recusas que chegaram ANTES do fim do meu traco (o Host recusa ja no BEGIN).
    std::set<uint32_t> rejected_refs_;
    // Estrutura que o Host conhece (oficial) mais o que ja foi enviado: base da proxima diferenca.
    LayerTree expected_tree_;
    std::unordered_set<uint64_t> sent_tip_hashes_;
    uint64_t SendTipOnce(const BrushTip& tip);
    // --- Retomada (F35) ---
    ReliableOutbox outbox_;              // meus quadros confiáveis ainda não confirmados
    std::deque<uint64_t> action_marks_;  // número do primeiro quadro de cada ação na fila
    uint64_t rx_count_ = 0;              // quadros confiáveis do Host já recebidos
    uint64_t rx_acked_ = 0;              // o último valor que confirmei ao Host
    QTimer ack_timer_;
    QTimer reconnect_timer_;
    QElapsedTimer offline_since_;
    Nonce session_token_{};
    int reconnect_attempt_ = 0;
    uint32_t open_stroke_ref_ = 0;       // traço local começado e ainda sem fim
    bool has_session_ = false;           // já recebi o Welcome (tenho token para voltar)
    bool document_replaced_ = false;     // o documento à mostra é o de antes de um redimensionamento
    size_t dropped_actions_ = 0;         // ações minhas que o redimensionamento descartou
    bool resuming_ = false;              // caí e ainda não voltei ao estado pronto
};

} // namespace Draw::Coop
