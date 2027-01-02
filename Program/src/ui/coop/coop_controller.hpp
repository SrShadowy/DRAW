#pragma once

#include "../../core/linework/linework_history.hpp"
#include "../../net/coop_edit_messages.hpp"
#include "../../net/coop_protocol.hpp"
#include "../../net/coop_session.hpp"
#include "../document/history_panel_widget.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "coop_room_panel.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QTimer>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

class StartMain;
class QAction;
class QActionGroup;
class QMenu;
class QToolButton;

namespace Draw {

class Canvas;
class CoopInviteDialog;
struct CoopHostRequest;
struct CoopJoinRequest;

// Menu "Conexao" e ciclo de vida de uma sala do Draw Coop (F14/C1-C2): criar, entrar, sair,
// participantes, enderecos, cursores ao vivo, edicao sincronizada e permissoes da sala.
// Filho da janela; vive enquanto ela viver.
class CoopController final : public QObject {
    Q_OBJECT
public:
    // Cria o controlador e insere o menu "Conexao" antes de `insert_before` (nulo = no fim).
    static CoopController* Install(StartMain& window, QAction* insert_before);
    ~CoopController() override;

private:
    CoopController(StartMain& window, QAction* insert_before);

    // --- Menu e ciclo da sessao (coop_controller.cpp) ---------------------------------
    void BuildMenu(QAction* insert_before);
    void BuildModeMenu();
    // Salas (coop_controller_rooms.cpp): a janela, criar, entrar e passar o convite ou os endereços.
    void OpenRooms(bool create);
    void HostRoom(const CoopHostRequest& request);
    void JoinRoom(const CoopJoinRequest& request);
    void OnInviteReady(const QString& room_id);
    void ShareRoom();
    // O que a janela mostra da sala (coop_controller_panel.cpp): painel, rodapé e janela do convite.
    void BuildRoomPanel();
    void OpenRoomDock();   // ao entrar numa sala
    void ShowRoomDock();
    void WatchLink(Coop::CoopSession* session);
    void SetLink(CoopLink link);
    [[nodiscard]] CoopLink ShownLink() const;
    [[nodiscard]] std::vector<CoopPerson> PeopleInRoom() const;
    void RefreshRoomPanel();
    void RemovePerson(quint16 peer_id, bool ban);
    void RememberServer(bool online, const QUrl& server);
    void ShowInvitation(const QString& room_id);
    void LeaveRoom();
    void FillParticipantsMenu();
    void AttachSession(Coop::CoopSession* session);
    void OnClientJoined();
    void OnRemoteCursor(const Coop::CursorMsg& cursor);
    void OnPeerLeft(quint16 peer_id);
    void OnPeersChanged();
    void OnEnded(const QString& reason);
    void OnLocalCursor(int x, int y);
    void RefreshUi();
    void RepaintIfShowingSession();
    [[nodiscard]] bool ShowingSessionCanvas() const;

    // --- Edicao sincronizada (coop_controller_edit.cpp) -------------------------------
    void AttachEditSession(Coop::CoopSession* session);
    void AttachParticipantToggle(QAction* act, uint16_t peer_id, bool next_spectator);
    void InstallEditHooks();
    void NameNextEditFromHistory();
    Coop::MoveSent SubmitMove(const Coop::MoveBase& base, Coop::PlaneMove move);
    [[nodiscard]] LayerPanelWidget::CoopLayerHooks BuildLayerPanelHooks();
    void RemoveEditHooks();
    void OnTilesChanged(int layer_id, const Coop::TileList& tiles);
    void OnLayersChanged(int select_layer_id);
    void OnOwnersChanged();
    void OnRoomModeChanged(int mode);
    // Meus passos na sala, para o painel de histórico (nullopt = outro documento à mostra).
    [[nodiscard]] std::optional<HistoryPanelWidget::Steps> RoomSteps() const;
    void OnEditRejected(const QString& reason);
    void OnLocalLineworkEdit(int layer_id, const LineworkChangeLog& log);
    void OnLineworkChanged(int layer_id);
    // Estrutura de camadas (C3a): a UI mudou o documento; verifica ja e publica com atraso curto.
    void OnLocalLayerEdit();
    void FlushLayerEdits();
    void OnNetworkNotice(Draw::Coop::NetworkNoticeKind kind, const QString& text, int progress_percent);
    void OnNetworkLatencyUpdated(int rtt_ms, int sync_ms);
    void SyncPerfMonitor();
    // Retomada depois de queda (F35, coop_controller_resume.cpp).
    void AttachResumeSession(Coop::CoopSession* session);
    void OnDocumentAboutToReload();
    void OnDocumentReloaded();
    void OnPeerLink(quint16 peer_id, bool online);
    [[nodiscard]] bool AllowStroke(int layer_id);
    [[nodiscard]] bool BlocksEdit(const QString& what);
    void NotifyThrottled(const QString& message);
    // Colar/soltar imagem (coop_controller_paste.cpp).
    void PasteLayer(const std::shared_ptr<Layer>& content);
    void FillPastedLayer(int layer_id);
    void FillPastedMask(const Layer& content, Layer& layer);
    // F25: a máscara desta camada acabou de ser editada aqui; `step` é o passo que ficou no histórico.
    void SubmitMaskEdit(const HistoryItem& step);
    [[nodiscard]] QString NickOf(uint16_t peer_id) const;
    // F9a: grava apelido (e, ao entrar, o ultimo endereco) em settings.bin.
    void PersistCoopIdentity(bool with_address);

    StartMain& window_;
    QMenu* menu_ = nullptr;
    QMenu* participants_menu_ = nullptr;
    QMenu* mode_menu_ = nullptr;
    QActionGroup* mode_group_ = nullptr;
    QAction* act_host_ = nullptr;
    QAction* act_join_ = nullptr;
    QAction* act_leave_ = nullptr;
    QAction* act_addresses_ = nullptr;
    QToolButton* status_button_ = nullptr;
    CoopRoomPanel* room_panel_ = nullptr;
    QPointer<CoopInviteDialog> invite_dialog_;
    bool opened_room_dock_ = false;   // fui eu que abri o painel, então fecho ao sair

    QPointer<Coop::CoopSession> session_;
    std::shared_ptr<Canvas> session_canvas_;
    std::map<uint16_t, Coop::PeerInfo> peers_;
    QString room_name_;
    uint16_t host_port_ = 0;
    bool online_room_ = false;
    QUrl room_server_;        // onde está a sala online
    QString server_name_;     // como a pessoa conhece esse servidor
    bool room_has_password_ = false;
    // O que se copia para chamar mais gente: o convite ou, para quem entrou pela rede, o endereço usado.
    // Vazio no anfitrião pela rede (são vários endereços) e enquanto o servidor não abre a sala.
    QString invite_;
    CoopLink link_ = CoopLink::Opening;
    bool server_lost_ = false;
    std::set<uint16_t> away_peers_;   // caíram e estão tentando voltar
    bool joined_ = false;
    bool user_leaving_ = false;
    QElapsedTimer cursor_throttle_;
    QElapsedTimer notify_throttle_;
    QString last_notice_;
    uint32_t local_stroke_ref_ = 0;
    int32_t local_stroke_plane_ = -1;   // a camada do traço ou a máscara dela (coop_plane.hpp)
    QTimer layer_edit_timer_;   // junta rajadas (arrastar o slider de opacidade) num pedido
    std::vector<QMetaObject::Connection> panel_connections_;
    bool applying_layer_change_ = false;
    QString last_nick_;
    QString last_join_address_;
    QString pending_failure_;   // motivo real quando a propria UI encerra a sessao por erro
    int last_rtt_ms_ = -1;
    int last_sync_ms_ = -1;
    bool net_stalled_ = false;
    std::deque<std::pair<std::string, std::shared_ptr<Layer>>> pending_pastes_;   // aguardando a camada
};

} // namespace Draw
