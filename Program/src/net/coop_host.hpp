#pragma once

#include "coop_undo_units.hpp"
#include "coop_authority.hpp"
#include "coop_connection.hpp"
#include "coop_reliable.hpp"
#include "coop_room_listener.hpp"
#include "coop_session.hpp"
#include "coop_tcp_transport.hpp"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QTimer>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Draw::Coop {

struct HostConfig {
    std::string room_name;
    std::string nick;
    std::string password;
    // Exige que HelloMsg::app_version bata exatamente (senao RejectReason::VersionMismatch).
    // Default nao vazio: a protecao vale tambem fora da UI.
    std::string app_version = kCoopAppVersion;
    QHostAddress bind_address = QHostAddress::Any;
    uint16_t port = kDefaultPort;   // 0 = porta livre escolhida pelo SO (testes)
    size_t max_peers = kMaxPeers;   // inclui o Host
    // Sala online: os convidados chegam por este servidor, e `bind_address` e `port` não contam.
    QUrl room_server;
    bool listed = true;   // aparece na lista de salas do servidor
    RoomMode mode = RoomMode::PerLayer;
    SessionTimeouts timeouts;
    ResendLimits resend;   // teto, por participante, dos quadros ainda não confirmados (F35)
    size_t max_backlog_bytes = kMaxPeerBacklogBytes;   // o que espera um participante ler
    // Documento oficial da sala. Com ele o Host sincroniza edicoes (C2); sem ele so presenca (C1).
    std::shared_ptr<Canvas> document;
    // Opcional: snapshot customizado. Padrao: DrawIO::SaveToBuffer(*document) quando alguem entra.
    std::function<Bytes()> snapshot_provider;
};

// Host autoritativo (ficha 16): aceita conexoes, faz o handshake, envia o snapshot e repassa
// presenca. O proprio Host e o participante 0.
class CoopHost final : public CoopSession {
    Q_OBJECT
public:
    explicit CoopHost(QObject* parent = nullptr);
    ~CoopHost() override;

    // false + `error` legivel se nao puder abrir a sala.
    bool Start(const HostConfig& config, QString& error);
    [[nodiscard]] uint16_t ServerPort() const;   // 0 numa sala online
    [[nodiscard]] bool IsOnline() const { return !config_.room_server.isEmpty(); }
    // Conexoes ainda mantidas (inclui entrando e fechando). Para diagnostico e testes.
    [[nodiscard]] size_t ConnectionCount() const noexcept { return peers_.size(); }
    // Diagnostico e testes: soma de quadros codificados pelas conexoes dos peers.
    [[nodiscard]] size_t PeerEncodeCount() const noexcept;
    // Diagnostico e testes: (quadros StrokePoints recebidos, pontos dentro deles) desde o reset.
    [[nodiscard]] std::pair<size_t, size_t> StrokeCounters() const noexcept {
        return {stroke_point_frames_, stroke_points_};
    }
    void ResetStrokeCounters() noexcept { stroke_point_frames_ = 0; stroke_points_ = 0; }
    // Diagnostico e testes: ladrilhos de commit difundidos (inteiros, só a diferença) e os bytes
    // de pixels deles, por participante, desde a abertura da sala. Somados por participante: os que
    // o autor recebeu só como confirmação e os que saíram da fila porque um mais novo os substituiu.
    struct CommitTileCounters {
        size_t full_tiles = 0;
        size_t diff_tiles = 0;
        size_t pixel_bytes = 0;
        size_t confirmed_tiles = 0;
        size_t superseded_tiles = 0;
    };
    [[nodiscard]] CommitTileCounters CommitCounters() const noexcept { return commit_counters_; }
    // F35: participantes que caíram e ainda podem voltar (continuam na sala, sem conexão).
    [[nodiscard]] size_t SuspendedCount() const noexcept { return suspended_.size(); }
    // Diagnóstico e testes: quadros confiáveis enviados a um participante e ainda não confirmados.
    [[nodiscard]] size_t PendingResendFrames(uint16_t peer_id) const noexcept;
    // Testes: corta a conexão de um participante como uma queda de rede (sem aviso).
    void DebugDropPeer(uint16_t peer_id);
    // Testes: esquece o que estava guardado para um participante, como se a fila dele tivesse
    // estourado (a próxima volta dele precisa do documento inteiro).
    void DebugForgetResendHistory(uint16_t peer_id);

    [[nodiscard]] bool IsHost() const noexcept override { return true; }
    [[nodiscard]] bool IsActive() const noexcept override { return listener_ && listener_->IsListening(); }
    [[nodiscard]] std::vector<PeerInfo> Peers() const override;
    [[nodiscard]] uint16_t LocalPeerId() const noexcept override { return kHostPeerId; }
    void SendLocalCursor(const CursorMsg& cursor) override;
    void Leave() override;

    [[nodiscard]] std::shared_ptr<Canvas> Document() const override { return config_.document; }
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
    [[nodiscard]] std::optional<RejectedReason> CheckLocalLayerEdits() const override { return std::nullopt; }
    void RevertLocalLayerEdits() override {}
    void PublishLocalLayerEdits() override;
    void PublishLocalLineworkEdits(int32_t layer_id, const std::vector<LineworkDelta>& deltas) override;
    void RequestMergeDown(int32_t layer_id) override;
    void RequestDuplicate(int32_t layer_id) override;
    void RequestMergeShown(bool flatten) override;
    void SubmitDelta(int32_t layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                     const OldTiles& old_tiles, bool join_previous = false, const MaskChange& mask = {}) override;
    [[nodiscard]] uint64_t EditStamp() const override;
    MoveSent SubmitMove(const MoveBase& base, PlaneMove move) override;
    bool RequestUndo() override;
    [[nodiscard]] bool CanUndoInSession() const override;
    bool RequestRedo() override;
    [[nodiscard]] bool CanRedoInSession() const override;
    [[nodiscard]] SessionHistory OwnHistory() const override;
    void SetPeerSpectator(uint16_t peer_id, bool spectator) override;

    // Tira um participante da sala, mesmo que ele esteja reconectando (coop_host_remove.cpp). Com `ban`,
    // ninguém novo entra da internet dele enquanto a sala durar. false = ele já não estava.
    bool RemovePeer(uint16_t peer_id, bool ban);
    // So o anfitriao (§6b): muda o modo para todos / passa uma camada a outro participante.
    void SetRoomMode(RoomMode mode);
    bool TransferLayer(int32_t layer_id, uint16_t new_owner);
    // F44d (coop_host_resize.cpp): muda o tamanho do canvas da sala. Todos recebem o documento
    // inteiro de novo e o desfazer da sala recomeça vazio. false = medida inválida (nada mudou).
    bool ResizeDocument(int32_t width, int32_t height, CanvasAnchor anchor, double dpi);

    static constexpr uint16_t kHostPeerId = 0;

    // Sala online: o ID que o servidor deu, que é o convite (vazio até inviteReady).
    [[nodiscard]] QString RoomId() const;

signals:
    // O servidor abriu a sala, ou ela voltou depois de uma queda. O ID pode ter mudado.
    void inviteReady(const QString& room_id);
    // O servidor de salas caiu: quem já entrou continua, e a volta chega por inviteReady.
    void roomServerLost();

private:
    enum class Stage { AwaitHello, AwaitAuth, AwaitJoin, AwaitReady, Ready };

    // Entrada em andamento: o documento e serializado num worker e enviado em fluxo; edicoes
    // feitas depois da copia ficam na fila deste peer ate o snapshot terminar (nunca no meio dele).
    struct SnapshotSend {
        uint64_t id = 0;   // um worker que serializou um documento já trocado não vale para este envio
        std::shared_ptr<const Bytes> data;   // nulo enquanto o worker serializa
        uint32_t crc = 0;
        uint64_t base_seq = 0;
        size_t offset = 0;
        int last_percent = -1;
        bool has_room_state = false;
        RoomMode mode = RoomMode::PerLayer;
        LayerOwnersMsg owners;               // estado da sala NO MOMENTO da copia
        std::vector<TileVersionEntry> versions;
        // Quadros prontos, compartilhados: um peer entrando nao copia o payload de novo.
        std::vector<std::shared_ptr<const Bytes>> queued_edits;
        size_t queued_bytes = 0;

        void QueueEdit(const std::shared_ptr<const Bytes>& frame) {
            queued_edits.push_back(frame);
            queued_bytes += frame->size();
        }
    };

    // O que acompanha um participante através de uma queda de conexão (F35): os dois fluxos
    // confiáveis e o que ele deixou pela metade.
    struct LinkState {
        ReliableOutbox outbox;            // quadros confiáveis enviados a ele e ainda não confirmados
        uint64_t rx_count = 0;            // quadros confiáveis dele já recebidos
        uint64_t rx_acked = 0;            // o último valor confirmado a ele
        uint32_t last_request_ref = 0;    // maior client_ref de pedido já visto (repetido = ignorado)
        Nonce session_token{};
        // Ponteiro, nao optional inline: o GCC/MinGW em -O3 nao prova que o vector dentro de um
        // optional engajado no Peer esta construido (-Wmaybe-uninitialized no move do delta).
        std::unique_ptr<DeltaSubmitMsg> partial_delta;   // partes ja recebidas de um delta grande
        // Gesto de Linework em várias operações: a área suja e a primeira recusa até a última chegar.
        RectI linework_dirty;
        std::optional<RejectedReason> linework_rejection;
        StrokePointsMsg pending_points;   // lote recebido e ainda não pintado por inteiro
        size_t next_point = 0;
        std::optional<uint32_t> ending_stroke;   // o fim chegou e o traço ainda não foi todo pintado
        bool ack_due = false;
        bool document_replaced = false;   // F44d: ele ainda não confirmou o documento redimensionado
    };

    struct Peer {
        std::unique_ptr<CoopConnection> conn;
        Stage stage = Stage::AwaitHello;
        PeerInfo info;
        std::unique_ptr<SessionKeys> keys;   // entre o Challenge e o Auth
        std::unique_ptr<SnapshotSend> snapshot;
        LinkState link;
        uint16_t resume_peer_id = 0;      // Resume recebido: o participante que esta conexão quer retomar
        uint64_t resume_received = 0;     // quantos quadros confiáveis meus ele diz já ter
        bool final_close = false;         // fechada por recusa ou substituída: não fica à espera de volta
        bool resumed = false;             // voltou pelo caminho do documento inteiro
        bool reloading = false;           // F44d: já estava na sala e recebe o documento redimensionado
        uint32_t stale_readies = 0;       // F44d: Ready de um documento trocado antes de ele chegar aqui
        uint64_t pending_ping_token = 0;
        QElapsedTimer ping_rtt_timer;
        QElapsedTimer cursor_rate_timer;
        QElapsedTimer last_resync;
        QString peer_key;   // CoopTransport::PeerKey
        int last_rtt_ms = -1;
        bool awaiting_pong = false;
        bool net_degraded = false;
        bool sent_bye = false;
        bool has_cursor_frame = false;
        bool last_cursor_visible = false;
    };

    // Participante sem conexão, dentro do prazo para voltar. Segue na sala: mesmo id, mesmas
    // camadas, mesmo desfazer. As edições dos outros continuam entrando na fila dele.
    struct SuspendedPeer {
        PeerInfo info;
        LinkState link;
        QString peer_key;
        qint64 since_ms = 0;      // uptime_ no momento da queda
        bool was_ready = false;   // já fazia parte da sala (false = caiu ainda entrando)
        bool needs_document = false;   // caiu recebendo o documento, ou ele mudou de tamanho
    };

    void OnNewConnection();
    void OnFrame(uint64_t key, const Frame& frame);
    void HandleHello(Peer& peer, const Frame& frame);
    void HandleAuth(Peer& peer, const Frame& frame);
    void HandleJoin(uint64_t key, Peer& peer, const Frame& frame);
    void Admit(uint64_t key, Peer& peer, const std::string& nick);   // participante novo
    // Ainda não provou a senha ou não disse quem é.
    [[nodiscard]] static bool IsEntering(const Peer& peer) noexcept { return peer.stage < Stage::AwaitReady; }
    void HandleReady(Peer& peer);
    void HandleCursor(Peer& peer, const Frame& frame);
    void HandlePong(Peer& peer, const Frame& frame);
    void SendPingProbe(Peer& peer);
    // Corta quem deixou acumular mais do que o teto. true = cortou. Quem caiu por conexão ruim
    // volta sozinho e recebe o documento inteiro (F35).
    bool CutIfBacklogged(Peer& peer);
    [[nodiscard]] int MaxPeerRttMs() const noexcept;
    // Edicao (coop_host_edit.cpp)
    bool HandleEditFrame(Peer& peer, const Frame& frame);
    void HandleStrokeBegin(Peer& peer, const Frame& frame);
    void HandleStrokePoints(Peer& peer, const Frame& frame);
    // coop_host_stroke.cpp: pinta uma fatia do que falta do traço deste participante e, no fim dele,
    // manda o commit. true = não sobrou nada.
    [[nodiscard]] bool ContinueStroke(Peer& peer);
    [[nodiscard]] bool PaintStrokeSlice(uint16_t peer_id, LinkState& link, TileList& dirty);
    void HandleStrokeEnd(Peer& peer, const Frame& frame);
    void HandleCustomTipData(Peer& peer, const Frame& frame);
    void HandleLayerOpRequest(Peer& peer, const Frame& frame);
    void HandleLayerEditRequest(Peer& peer, const Frame& frame);
    void HandleLineworkOpRequest(Peer& peer, const Frame& frame);
    void HandleDeltaSubmit(Peer& peer, const Frame& frame);
    void HandleMoveSubmit(Peer& peer, const Frame& frame);
    void HandleUndoRequest(Peer& peer, const Frame& frame);
    void HandleRedoRequest(Peer& peer, const Frame& frame);
    void HandleResyncRequest(Peer& peer, const Frame& frame);
    void SendTileSubsetToPeer(Peer& peer, int32_t layer_id,
                              const std::vector<std::pair<int32_t, int32_t>>& tiles);
    void StartChecksumTimer();
    void PublishLayerChecksums();
    void RecordHostUndo(const CommitResult& commit);
    void RecordHostRedo(const CommitResult& commit);
    void BroadcastLineworkState(int32_t layer_id, uint16_t author, uint32_t client_ref);
    // Difunde a arvore se mudou desde a ultima (ou sempre, com `force`: ressincroniza quem errou).
    void PublishLayerTree(bool force = false);
    // Mesclar/duplicar de `peer` (0 = o proprio anfitriao). Recusa volta no `rejection`.
    void ExecuteMergeDown(uint16_t peer, uint32_t client_ref, int32_t layer_id,
                          std::optional<RejectedReason>& rejection);
    void ExecuteDuplicate(uint16_t peer, uint32_t client_ref, int32_t layer_id,
                          std::optional<RejectedReason>& rejection);
    void ExecuteMergeShown(uint16_t peer, uint32_t client_ref, bool flatten,
                           std::optional<RejectedReason>& rejection);
    // Difusão de um commit (coop_host_commit.cpp). Cada participante recebe, por ladrilho, a forma
    // mais leve que serve para ele: confirmação (o autor), diferença ou inteiro.
    struct CommitTileFrames;
    void BroadcastCommit(const CommitResult& commit);
    [[nodiscard]] std::vector<SharedFrame> ChooseCommitFrames(std::vector<CommitTileFrames>& tiles, bool is_author,
                                                              LinkState& link, CoopConnection* conn);
    // Tira os pixels de `tiles` (chaves de ladrilho da camada) dos quadros que ainda esperam: o
    // commit que vai entrar na fila traz esses ladrilhos inteiros.
    void DropSupersededTiles(int32_t layer_id, const std::unordered_set<uint64_t>& tiles, LinkState& link,
                             CoopConnection* conn);
    void BroadcastLayerOwner(int32_t layer_id);
    void OnPeerLeftDocument(uint16_t peer_id);
    void SendRejected(Peer& peer, uint32_t client_ref, RejectedReason reason);
    // Edicoes vao tambem a quem esta ENTRANDO: chegam depois do snapshot na fila do socket.
    void BroadcastEdit(MsgType type, const Bytes& payload);
    void StartSnapshot(uint64_t key, Peer& peer);
    // As duas metades do envio: o estado da sala na hora da cópia, e a serialização (uma só para
    // todos os destinos, por par chave do participante + SnapshotSend::id).
    void PrepareSnapshot(Peer& peer);
    void SerializeSnapshot(std::vector<std::pair<uint64_t, uint64_t>> targets);
    void SendResizedDocument();
    static void RestartLink(LinkState& link);
    // Já faz parte da sala para os outros, mesmo que esteja recebendo o documento de novo.
    [[nodiscard]] static bool InRoom(const Peer& peer) noexcept {
        return peer.stage == Stage::Ready ||
               (peer.stage == Stage::AwaitReady && (peer.resumed || peer.reloading));
    }
    void OnSnapshotSerialized(uint64_t key, uint64_t snapshot_id, std::shared_ptr<const Bytes> data, uint32_t crc);
    void PumpSnapshot(uint64_t key);
    void FinishSnapshot(Peer& peer);
    void Reject(Peer& peer, RejectReason reason, const std::string& detail = {});
    void Drop(uint64_t key);
    // `include_joining`: tambem quem esta entrando (AwaitReady) — presenca precisa chegar a eles.
    void Broadcast(MsgType type, const Bytes& payload, uint16_t except_peer_id,
                   bool include_joining = false);
    // Escreve o MESMO quadro ja codificado em todos os peers (sem EncodeFrame por peer).
    void BroadcastFrame(const SharedFrame& frame, uint16_t except_peer_id,
                        bool include_joining = false);
    void OnHeartbeat();
    [[nodiscard]] size_t ReadyOrJoiningCount() const;
    // `except` = a conexão que está perguntando (o apelido dela mesma não conta).
    [[nodiscard]] bool NickInUse(const std::string& nick, const Peer* except = nullptr) const;
    // Retomar depois de queda (F35, coop_host_resume.cpp)
    void HandleResume(uint64_t key, Peer& peer, const Frame& frame);
    void HandleAck(Peer& peer, const Frame& frame);
    // Envia um quadro do fluxo confiável: entra na fila do participante e sai se houver conexão.
    void SendReliable(Peer& peer, const SharedFrame& frame);
    void SendReliable(Peer& peer, MsgType type, const Bytes& payload);
    // Pedido com client_ref já visto deste participante: é repetição, não se aplica de novo.
    [[nodiscard]] bool IsRepeatedRequest(Peer& peer, uint32_t client_ref);
    void NoteReliableFrame(Peer& peer);
    void SendPendingAcks();
    // A conexão caiu sem despedida: guarda o participante à espera da volta.
    void SuspendPeer(std::map<uint64_t, Peer>::iterator it);
    void ExpireSuspendedPeers();
    // Saída definitiva de quem já estava pronto: documento, presença e avisos.
    void FinalizePeerLeft(uint16_t peer_id, const QString& nick, bool announce_loss);
    [[nodiscard]] uint16_t FindSessionByToken(const Nonce& token, const std::string& nick,
                                              const Peer* except) const;
    // Autenticado um Resume: devolve o participante à conexão nova. false = a sessão não existe
    // mais (prazo vencido): segue como entrada nova.
    [[nodiscard]] bool ResumeSession(uint64_t key, Peer& peer);
    void SendOfflinePeersTo(Peer& peer);
    [[nodiscard]] size_t ParticipantCount() const;

    HostConfig config_;
    [[nodiscard]] bool OpenListener(QString& error);
    void OnRoomReady(const QString& room_id);
    void OnOnlineRoomFailed(const QString& reason);
    void EndRoom(const QString& reason);
    QString announced_room_id_;
    std::unique_ptr<CoopListener> listener_;   // nulo até Start
    QTimer heartbeat_;
    std::map<uint64_t, Peer> peers_;   // chave = ordem de chegada (estavel, deterministica)
    std::map<uint16_t, SuspendedPeer> suspended_;   // por peer_id (F35)
    QTimer ack_timer_;
    uint64_t next_key_ = 1;
    uint16_t next_peer_id_ = kHostPeerId + 1;
    uint64_t ping_token_ = 0;
    uint64_t next_snapshot_id_ = 0;
    std::unique_ptr<CoopAuthority> authority_;
    uint32_t next_local_ref_ = 0;
    size_t stroke_point_frames_ = 0;   // diagnostico: um quadro por lote de pontos
    size_t stroke_points_ = 0;
    CommitTileCounters commit_counters_;
    StrokeBase local_stroke_base_;   // marca do começo do traço do próprio anfitrião
    LayerTree last_tree_;   // ultima LAYER_TREE difundida (ou a do documento ao abrir a sala)
    std::unordered_map<uint64_t, BrushTipPtr> tip_cache_;
    std::deque<uint64_t> tip_cache_order_;
    QTimer checksum_timer_;
    size_t next_checksum_layer_ = 0;
    SheetOrigin sheet_origin_;
    CoopUndoUnits host_undo_;   // F39d: por gesto
    CoopUndoUnits host_redo_;
    bool host_join_next_ = false;   // o próximo commit do anfitrião entra no gesto do anterior
    CoopUndoUnits::Step host_step_;   // nome e camada do próximo passo do anfitrião (histórico)
    QElapsedTimer uptime_;
    std::unordered_map<QString, int> auth_failures_;
    std::unordered_map<QString, qint64> auth_bans_;
    std::set<QString> room_bans_;        // CoopTransport::PeerKey de quem foi banido
    std::set<Nonce> removed_sessions_;   // de quem saiu à força: o DRAW dele volta sozinho, e não pode
};

} // namespace Draw::Coop
