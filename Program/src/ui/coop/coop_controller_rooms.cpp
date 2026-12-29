// CoopController: criar e entrar em salas, por IP ou pelo servidor de salas online (F66).
// Separado de coop_controller.cpp (teto G5).

#include "../../core/base/logger.hpp"
#include "../../net/coop_client.hpp"
#include "../../net/coop_host.hpp"
#include "../../net/coop_room_server.hpp"
#include "../common/ui_text.hpp"
#include "../main_window/startmain.h"
#include "coop_controller.hpp"
#include "coop_rooms_dialog.hpp"

#include <QApplication>
#include <QClipboard>
#include <QMessageBox>
#include <QStatusBar>

namespace Draw {

namespace {
constexpr int kStatusMessageMs = 8000;

int SlowRttFor(bool online) {
    return online ? Coop::kSlowOnlineRttWarningMs : Coop::kSlowRttWarningMs;
}
} // namespace

void CoopController::OpenRooms(bool create) {
    if (session_) {
        return;
    }
    const auto page = create ? CoopRoomsDialog::Page::Create : CoopRoomsDialog::Page::Home;
    CoopRoomsDialog dialog(page, last_nick_, last_join_address_,
                           QString::fromStdString(window_.SettingsStore().Settings().coop_room_server), &window_);
    connect(&dialog, &CoopRoomsDialog::ServerChosen, this, [this](const QString& server) {
        window_.SettingsStore().UpdateCoopRoomServer(server.toStdString());
    });
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    last_nick_ = dialog.Nick();
    if (dialog.WantsToCreate()) {
        PersistCoopIdentity(false);
        HostRoom(dialog.HostRequest());
    } else {
        JoinRoom(dialog.JoinRequest());
    }
}

void CoopController::HostRoom(const CoopHostRequest& request) {
    std::shared_ptr<Canvas> doc = window_.ActiveCanvas();
    if (!doc) {
        window_.statusBar()->showMessage(UiText::tr("Abra ou crie um desenho antes de criar a sala."), kStatusMessageMs);
        return;
    }
    Coop::HostConfig config;
    config.room_name = request.room_name;
    config.nick = last_nick_.toStdString();
    config.password = request.password;
    config.app_version = Coop::kCoopAppVersion;
    config.port = request.port;
    config.max_peers = static_cast<size_t>(request.capacity);
    config.mode = request.mode;
    config.document = doc;   // o Host sincroniza edicoes sobre o documento aberto
    if (request.online) {
        config.room_server = request.room_server;
        config.listed = request.listed;
    }
    config.timeouts.slow_rtt_ms = SlowRttFor(request.online);
    window_.GetCanvasWidget()->PerfMonitor().SetCoopSlowRtt(config.timeouts.slow_rtt_ms);

    auto* host = new Coop::CoopHost(this);
    QString error;
    if (!host->Start(config, error)) {
        host->deleteLater();
        QMessageBox::warning(&window_, UiText::tr("Criar sala"), error);
        return;
    }
    session_canvas_ = doc;
    room_name_ = QString::fromStdString(request.room_name);
    host_port_ = host->ServerPort();
    invite_.clear();
    room_has_password_ = !request.password.empty();
    RememberServer(request.online, request.room_server);
    joined_ = true;
    AttachSession(host);
    connect(host, &Coop::CoopHost::inviteReady, this, &CoopController::OnInviteReady);
    window_.GetCanvasWidget()->CoopCursors().Bind(doc.get());
    InstallEditHooks();
    OnPeersChanged();
    if (request.online) {
        LOG_INFO("Coop", "Abrindo uma sala no servidor de salas");
        window_.statusBar()->showMessage(
            UiText::tr("Abrindo a sala no servidor... Se ele estiver dormindo, leva até 1 minuto."), kStatusMessageMs);
    } else {
        LOG_INFO("Coop", "Sala '{}' aberta na porta {}", request.room_name, host->ServerPort());
        ShowInvitation({});
    }
}

void CoopController::JoinRoom(const CoopJoinRequest& request) {
    const bool typed = !request.typed_address.isEmpty();
    if (typed) {
        last_join_address_ = request.typed_address;
    }
    PersistCoopIdentity(typed);

    auto* client = new Coop::CoopClient(this);
    joined_ = false;
    const bool online = !request.room_id.isEmpty();
    RememberServer(online, request.room_server);
    invite_ = online ? Coop::FormatInvite(request.room_id, request.room_server) : last_join_address_;
    AttachSession(client);
    connect(client, &Coop::CoopClient::joined, this, &CoopController::OnClientJoined);
    Coop::ClientConfig config;
    config.host = request.host;
    config.port = request.port;
    config.room_id = request.room_id;
    config.room_server = request.room_server;
    config.timeouts.slow_rtt_ms = SlowRttFor(online);
    window_.GetCanvasWidget()->PerfMonitor().SetCoopSlowRtt(config.timeouts.slow_rtt_ms);
    config.nick = last_nick_.toStdString();
    config.password = request.password;
    config.app_version = Coop::kCoopAppVersion;
    window_.statusBar()->showMessage(typed ? UiText::tr("Conectando a ") + last_join_address_ + "..."
                                           : UiText::tr("Entrando na sala..."),
                                     kStatusMessageMs);
    client->Connect(config);
    RefreshUi();
}

void CoopController::OnInviteReady(const QString& room_id) {
    const QString invite = Coop::FormatInvite(room_id, room_server_);
    server_lost_ = false;
    if (invite == invite_) {
        RefreshRoomPanel();
        return;   // o servidor voltou, e o convite continua valendo
    }
    LOG_INFO("Coop", "Sala online aberta");   // sem o ID: o log costuma ser mandado para outras pessoas
    invite_ = invite;
    RefreshUi();
    ShowInvitation(room_id);
}

void CoopController::ShareRoom() {
    if (invite_.isEmpty()) {
        ShowInvitation({});
        return;
    }
    QApplication::clipboard()->setText(invite_);
    window_.statusBar()->showMessage(UiText::tr("Copiado: %1").arg(invite_), kStatusMessageMs);
}

} // namespace Draw
