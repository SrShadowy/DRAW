#include "coop_controller.hpp"
#include "../canvas/canvas_busy_overlay.hpp"
#include "coop_dialogs.hpp"
#include "coop_invite_dialog.hpp"
#include "../document/document_controller.hpp"
#include "../main_window/startmain.h"
#include "../../core/base/logger.hpp"
#include "../../net/coop_client.hpp"
#include "../../net/coop_host.hpp"
#include "../common/ui_text.hpp"

#include <QActionGroup>
#include <QApplication>
#include <QDockWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>
#include <utility>

namespace Draw {

namespace {

constexpr qint64 kCursorSendIntervalMs = 33;   // ~30 Hz: fluido sem inundar a rede
constexpr int kStatusMessageMs = 8000;
// Rajada de mudancas de camada (arrastar o slider de opacidade) vira um pedido so.
constexpr int kLayerEditDebounceMs = 60;

} // namespace

CoopController* CoopController::Install(StartMain& window, QAction* insert_before) {
    return new CoopController(window, insert_before);
}

CoopController::CoopController(StartMain& window, QAction* insert_before)
    : QObject(&window), window_(window) {
    // F9a: apelido/ultimo endereco vem de settings.bin (UserSettingsStore). O QSettings legado e
    // migrado e apagado pelo proprio store na primeira execucao; nao ha segunda fonte de verdade.
    const UserSettings& saved = window_.SettingsStore().Settings();
    const QString saved_nick = QString::fromStdString(saved.coop_nick).trimmed();
    last_nick_ = Coop::IsValidNick(saved_nick.toStdString()) ? saved_nick : DefaultCoopNick();
    last_join_address_ = QString::fromStdString(saved.coop_last_address).trimmed();
    BuildMenu(insert_before);
    BuildRoomPanel();
    if (CanvasWidget* canvas = window_.GetCanvasWidget()) {
        connect(canvas, &CanvasWidget::cursorMoved, this,
                [this](int x, int y, float) { OnLocalCursor(x, y); });
    }
    connect(&window_, &StartMain::documentTabClosed, this,
            [this](const std::shared_ptr<Canvas>& closed) {
                if (session_ && session_canvas_ && closed == session_canvas_) {
                    LeaveRoom();
                }
            });
    cursor_throttle_.start();
    notify_throttle_.start();
    layer_edit_timer_.setSingleShot(true);
    layer_edit_timer_.setInterval(kLayerEditDebounceMs);
    connect(&layer_edit_timer_, &QTimer::timeout, this, &CoopController::FlushLayerEdits);
    RefreshUi();
}

CoopController::~CoopController() {
    if (session_) {
        // A janela ja esta sendo destruida: nada de UI daqui em diante, so avisar a sala.
        session_->disconnect(this);
        session_->Leave();
    }
}

void CoopController::BuildMenu(QAction* insert_before) {
    menu_ = new QMenu(tr("&Conexão"), window_.menuBar());
    act_join_ = menu_->addAction(tr("&Desenhar junto..."));
    act_host_ = menu_->addAction(tr("&Criar sala..."));
    menu_->addSeparator();
    participants_menu_ = menu_->addMenu(tr("&Participantes"));
    BuildModeMenu();
    act_addresses_ = menu_->addAction(tr("En&dereços da sala..."));
    menu_->addSeparator();
    act_leave_ = menu_->addAction(tr("&Sair da sala"));

    connect(act_host_, &QAction::triggered, this, [this]() { OpenRooms(true); });
    connect(act_join_, &QAction::triggered, this, [this]() { OpenRooms(false); });
    connect(act_leave_, &QAction::triggered, this, &CoopController::LeaveRoom);
    connect(act_addresses_, &QAction::triggered, this, &CoopController::ShareRoom);
    connect(participants_menu_, &QMenu::aboutToShow, this, &CoopController::FillParticipantsMenu);
    window_.menuBar()->insertMenu(insert_before, menu_);
}

void CoopController::BuildModeMenu() {
    mode_menu_ = menu_->addMenu(tr("&Modo da sala"));
    mode_group_ = new QActionGroup(mode_menu_);
    mode_group_->setExclusive(true);
    for (Coop::RoomMode mode : {Coop::RoomMode::PerLayer, Coop::RoomMode::Free, Coop::RoomMode::HostOnly}) {
        QAction* act = mode_menu_->addAction(Coop::DescribeRoomMode(mode));
        act->setCheckable(true);
        act->setData(static_cast<int>(mode));
        mode_group_->addAction(act);
        connect(act, &QAction::triggered, this, [this, mode]() {
            if (auto* host = qobject_cast<Coop::CoopHost*>(session_.data())) {
                host->SetRoomMode(mode);
            }
        });
    }
}

void CoopController::OnClientJoined() {
    auto* client = qobject_cast<Coop::CoopClient*>(session_.data());
    if (!client || !client->Document()) {
        return;
    }
    // O documento da sala ja foi carregado pela sessao (antes de qualquer edicao chegar).
    room_name_ = QString::fromStdString(client->RoomName());
    session_canvas_ = client->Document();
    DocumentController::OpenCanvasAsDocument(window_, session_canvas_, UiText::tr("Sala: ") + room_name_);
    window_.GetCanvasWidget()->CoopCursors().Bind(session_canvas_.get());
    joined_ = true;
    InstallEditHooks();
    RefreshUi();
    SyncPerfMonitor();
}

void CoopController::LeaveRoom() {
    if (!session_) {
        return;
    }
    user_leaving_ = true;
    session_->Leave();
}

void CoopController::AttachSession(Coop::CoopSession* session) {
    session_ = session;
    user_leaving_ = false;
    last_rtt_ms_ = -1;
    last_sync_ms_ = -1;
    net_stalled_ = false;
    WatchLink(session);
    OpenRoomDock();
    connect(session, &Coop::CoopSession::peersChanged, this, &CoopController::OnPeersChanged);
    connect(session, &Coop::CoopSession::remoteCursor, this, &CoopController::OnRemoteCursor);
    connect(session, &Coop::CoopSession::remotePeerLeft, this, &CoopController::OnPeerLeft);
    connect(session, &Coop::CoopSession::ended, this, &CoopController::OnEnded);
    connect(session, &Coop::CoopSession::tilesChanged, this, &CoopController::OnTilesChanged);
    connect(session, &Coop::CoopSession::layersChanged, this, &CoopController::OnLayersChanged);
    connect(session, &Coop::CoopSession::ownersChanged, this, &CoopController::OnOwnersChanged);
    AttachEditSession(session);
    connect(session, &Coop::CoopSession::roomModeChanged, this, &CoopController::OnRoomModeChanged);
    connect(session, &Coop::CoopSession::editRejected, this, &CoopController::OnEditRejected);
    connect(session, &Coop::CoopSession::networkNotice, this, &CoopController::OnNetworkNotice);
    connect(session, &Coop::CoopSession::lineworkChanged, this, &CoopController::OnLineworkChanged);
    connect(session, &Coop::CoopSession::networkLatencyUpdated, this,
            &CoopController::OnNetworkLatencyUpdated);
}

void CoopController::OnRemoteCursor(const Coop::CursorMsg& cursor) {
    const auto it = peers_.find(cursor.peer_id);
    const QString nick = (it != peers_.end()) ? QString::fromStdString(it->second.nick) : QString("?");
    const uint32_t color = (it != peers_.end()) ? it->second.color_rgba : Coop::PeerColorFor(cursor.peer_id);
    window_.GetCanvasWidget()->CoopCursors().Upsert(cursor.peer_id, Vec2(cursor.x, cursor.y), color,
                                                    nick, cursor.visible);
    RepaintIfShowingSession();
}

void CoopController::OnPeerLeft(quint16 peer_id) {
    away_peers_.erase(peer_id);
    const auto it = peers_.find(peer_id);
    if (it != peers_.end()) {
        window_.statusBar()->showMessage(QString::fromStdString(it->second.nick) + UiText::tr(" saiu da sala."),
                                         kStatusMessageMs);
    }
    window_.GetCanvasWidget()->CoopCursors().Remove(peer_id);
    window_.GetCanvasWidget()->CoopStrokes().RemovePeer(peer_id);
    RepaintIfShowingSession();
}

void CoopController::OnPeersChanged() {
    std::map<uint16_t, Coop::PeerInfo> fresh;
    if (session_) {
        for (const Coop::PeerInfo& p : session_->Peers()) {
            fresh[p.peer_id] = p;
            if (joined_ && !peers_.count(p.peer_id) && p.peer_id != session_->LocalPeerId()) {
                window_.statusBar()->showMessage(QString::fromStdString(p.nick) + UiText::tr(" entrou na sala."),
                                                 kStatusMessageMs);
            }
        }
    }
    peers_ = std::move(fresh);
    RefreshUi();
    SyncPerfMonitor();
    OnOwnersChanged();   // apelidos mudaram: faixas do painel de camadas
}

void CoopController::OnEnded(const QString& reason) {
    const QString shown = pending_failure_.isEmpty() ? reason : pending_failure_;
    pending_failure_.clear();
    LOG_INFO("Coop", "Sessao encerrada: {}", shown.toStdString());
    const bool was_joined = joined_;
    const bool by_user = user_leaving_;
    RemoveEditHooks();
    if (session_) {
        session_->deleteLater();   // pode estar dentro de um sinal do proprio socket
    }
    session_ = nullptr;
    invite_.clear();
    if (invite_dialog_) {
        invite_dialog_->close();
    }
    if (std::exchange(opened_room_dock_, false) && !window_.IsImmersiveMode()) {
        window_.RoomDock()->hide();
    }
    session_canvas_.reset();
    peers_.clear();
    joined_ = false;
    user_leaving_ = false;
    local_stroke_ref_ = 0;
    last_rtt_ms_ = -1;
    last_sync_ms_ = -1;
    net_stalled_ = false;
    SyncPerfMonitor();
    window_.GetCanvasWidget()->CoopCursors().Clear();
    window_.GetCanvasWidget()->update();
    RefreshUi();

    if (by_user && was_joined) {
        if (CanvasBusyOverlay* overlay = window_.GetCanvasWidget()->BusyOverlay()) {
            overlay->HideBusyFor(BusySource::Coop);
        }
        window_.statusBar()->showMessage(shown, kStatusMessageMs);
        return;
    }
    if (by_user) {
        if (CanvasBusyOverlay* overlay = window_.GetCanvasWidget()->BusyOverlay()) {
            overlay->HideBusyFor(BusySource::Coop);
        }
    } else if (!shown.isEmpty()) {
        OnNetworkNotice(Coop::NetworkNoticeKind::Disconnected, shown, -1);
    }
    // NUNCA abrir modal aqui: este slot pode estar dentro do readyRead do socket da sessao. O
    // event loop aninhado do QMessageBox processaria a destruicao adiada do socket e, ao voltar,
    // o Qt tocaria num socket ja liberado (crash reproduzido em 5/10 no CoopE2EUi).
    const QString title = was_joined ? UiText::tr("Sala encerrada") : UiText::tr("Não foi possível entrar na sala");
    QPointer<StartMain> window(&window_);
    QTimer::singleShot(0, this, [window, title, shown, was_joined]() {
        if (!window) {
            return;
        }
        if (was_joined) {
            QMessageBox::information(window, title, shown);
        } else {
            QMessageBox::warning(window, title, shown);
        }
    });
}

void CoopController::OnLocalCursor(int x, int y) {
    if (!session_ || !joined_ || !ShowingSessionCanvas() ||
        cursor_throttle_.elapsed() < kCursorSendIntervalMs) {
        return;
    }
    cursor_throttle_.restart();
    Coop::CursorMsg cursor;
    cursor.x = x;
    cursor.y = y;
    cursor.tool = static_cast<uint8_t>(window_.GetCanvasWidget()->ActiveToolId());
    cursor.visible = true;
    session_->SendLocalCursor(cursor);
}

void CoopController::FillParticipantsMenu() {
    participants_menu_->clear();
    if (!session_) {
        participants_menu_->addAction(tr("(fora de sala)"))->setEnabled(false);
        return;
    }
    for (const auto& [id, peer] : peers_) {
        QString label = QString::fromStdString(peer.nick);
        if (id == session_->LocalPeerId()) {
            label += tr("  (você)");
        }
        if (id == Coop::CoopHost::kHostPeerId) {
            label += tr("  — anfitrião");
        } else if (peer.role == Coop::PeerRole::Spectator) {
            label += tr("  [Espectador]");
        }
        QAction* act = participants_menu_->addAction(CoopPeerSwatch(peer.color_rgba), label);
        AttachParticipantToggle(act, id, peer.role != Coop::PeerRole::Spectator);
    }
}

void CoopController::RefreshUi() {
    const bool in_session = (session_ != nullptr);
    const bool is_host = in_session && session_->IsHost();
    act_host_->setEnabled(!in_session);
    act_join_->setEnabled(!in_session);
    act_leave_->setEnabled(in_session);
    // O menu mostra só o que serve agora: fora da sala, entrar ou criar; dentro dela, o resto.
    for (QAction* outside : {act_host_, act_join_}) {
        outside->setVisible(!in_session);
    }
    for (QAction* inside : {participants_menu_->menuAction(), mode_menu_->menuAction(), act_addresses_, act_leave_}) {
        inside->setVisible(in_session);
    }
    act_leave_->setText(is_host ? tr("&Encerrar sala") : tr("&Sair da sala"));
    // Online, o convite só existe depois que o servidor abre a sala. Quem entrou também pode passar.
    const bool shows_addresses = !in_session || (is_host && !online_room_);
    act_addresses_->setText(shows_addresses ? tr("En&dereços da sala...") : tr("Copiar &convite"));
    act_addresses_->setEnabled(in_session && (shows_addresses || (joined_ && !invite_.isEmpty())));
    participants_menu_->setEnabled(in_session && joined_);
    mode_menu_->setEnabled(is_host);
    for (QAction* act : mode_group_->actions()) {
        act->setChecked(in_session && act->data().toInt() == static_cast<int>(session_->Mode()));
    }

    RefreshRoomPanel();
}

void CoopController::RepaintIfShowingSession() {
    if (ShowingSessionCanvas()) {
        window_.GetCanvasWidget()->update();
    }
}

bool CoopController::ShowingSessionCanvas() const {
    return session_canvas_ && window_.ActiveCanvas() == session_canvas_;
}

} // namespace Draw
