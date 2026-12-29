// CoopController: o que a janela mostra da sala — painel, rodapé e a janela do convite (F66).
// Separado de coop_controller.cpp (teto G5).

#include "../../net/coop_client.hpp"
#include "../../net/coop_host.hpp"
#include "../../net/coop_room_server.hpp"
#include "../common/ui_text.hpp"
#include "../main_window/startmain.h"
#include "coop_controller.hpp"
#include "coop_invite_dialog.hpp"
#include "coop_server_list.hpp"

#include <QDockWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTimer>
#include <algorithm>
#include <QToolButton>

namespace Draw {

namespace {

constexpr int kRemovedMessageMs = 5000;
constexpr int kMinRoomPanelPx = 120;   // no aperto, ainda aparecem o nome da sala e a conexão

// Leva `dock` até `height`, tirando dos vizinhos de coluna na medida da folga de cada um. Pedir só a
// altura dele ao Qt repartiria a coluna em proporção, e ele ficaria no meio do caminho.
void GrowDock(QMainWindow& window, QDockWidget& dock, int height) {
    const int missing = height - dock.height();
    if (dock.isFloating() || missing <= 0) {
        return;
    }
    QList<QDockWidget*> docks{&dock};
    int spare = 0;
    const auto spare_of = [](const QDockWidget& d) { return std::max(0, d.height() - d.minimumSizeHint().height()); };
    for (QDockWidget* other : window.findChildren<QDockWidget*>(Qt::FindDirectChildrenOnly)) {
        const bool same_column = other->x() == dock.x() && other->isVisible() && !other->isFloating() &&
                                 !other->visibleRegion().isEmpty();   // atrás de outra aba não conta
        if (other != &dock && same_column) {
            docks << other;
            spare += spare_of(*other);
        }
    }
    const int taken = std::min(missing, spare);
    QList<int> heights{dock.height() + taken};
    for (qsizetype i = 1; i < docks.size(); ++i) {
        heights << docks[i]->height() - (spare > 0 ? taken * spare_of(*docks[i]) / spare : 0);
    }
    window.resizeDocks(docks, heights, Qt::Vertical);
}

} // namespace

void CoopController::BuildRoomPanel() {
    room_panel_ = new CoopRoomPanel;
    // Rolável: a coluna já tem cor e camadas, e numa tela baixa a janela não pode crescer por causa da sala.
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMinimumHeight(kMinRoomPanelPx);
    scroll->setWidget(room_panel_);
    window_.RoomDock()->setWidget(scroll);
    connect(room_panel_, &CoopRoomPanel::OpenRequested, this, [this]() { OpenRooms(false); });
    connect(room_panel_, &CoopRoomPanel::ShareRequested, this, &CoopController::ShareRoom);
    connect(room_panel_, &CoopRoomPanel::LeaveRequested, this, &CoopController::LeaveRoom);
    connect(room_panel_, &CoopRoomPanel::RemoveRequested, this, &CoopController::RemovePerson,
            Qt::QueuedConnection);   // a pergunta de banir só abre com o menu já fechado
    connect(room_panel_, &CoopRoomPanel::SpectatorRequested, this, [this](quint16 peer_id, bool spectator) {
        if (session_) {
            session_->SetPeerSpectator(peer_id, spectator);
        }
    });

    status_button_ = new QToolButton;
    status_button_->setAutoRaise(true);
    status_button_->setObjectName("CoopStatusButton");
    status_button_->setToolTip(UiText::tr(
        "Mostrar o painel da sala.\n\nSincronizam: pinceladas, balde, gradiente, transformar, liquify, filtros, colar, "
        "camadas, Linework, desfazer e refazer. Ainda não: recortar o canvas."));
    status_button_->hide();
    connect(status_button_, &QToolButton::clicked, this, &CoopController::ShowRoomDock);
    window_.statusBar()->addPermanentWidget(status_button_);
}

void CoopController::OpenRoomDock() {
    if (!window_.RoomDock()->isHidden()) {
        return;
    }
    opened_room_dock_ = true;
    ShowRoomDock();
    // Só o espaço de que ele precisa, porque a lista de camadas divide a mesma coluna. Na volta ao laço de
    // eventos: a altura só vale depois que a janela arruma o painel recém-aberto.
    QTimer::singleShot(0, room_panel_, [this]() {
        QDockWidget* dock = window_.RoomDock();
        const int title = dock->height() - dock->widget()->height();
        GrowDock(window_, *dock, room_panel_->sizeHint().height() + title);
    });
}

void CoopController::ShowRoomDock() {
    if (!window_.IsImmersiveMode()) {
        window_.RoomDock()->show();
        window_.RoomDock()->raise();
    }
}

void CoopController::WatchLink(Coop::CoopSession* session) {
    link_ = CoopLink::Opening;
    server_lost_ = false;
    away_peers_.clear();
    connect(session, &Coop::CoopSession::networkLatencyUpdated, this, [this](int rtt_ms, int) {
        SetLink(rtt_ms >= window_.GetCanvasWidget()->PerfMonitor().CoopSlowRttMs() ? CoopLink::Slow : CoopLink::Good);
    });
    connect(session, &Coop::CoopSession::networkNotice, this, [this](Coop::NetworkNoticeKind kind) {
        if (kind == Coop::NetworkNoticeKind::Slow || kind == Coop::NetworkNoticeKind::Unstable) {
            SetLink(CoopLink::Slow);
        } else if (kind == Coop::NetworkNoticeKind::Reconnecting && session_ && !session_->IsHost()) {
            SetLink(CoopLink::Reconnecting);   // no anfitrião, quem caiu foi outra pessoa (OnPeerLink)
        } else if (kind == Coop::NetworkNoticeKind::Ok && link_ == CoopLink::Reconnecting) {
            SetLink(CoopLink::Good);
        }
    });
    if (auto* host = qobject_cast<Coop::CoopHost*>(session)) {
        connect(host, &Coop::CoopHost::roomServerLost, this, [this]() {
            server_lost_ = true;
            RefreshRoomPanel();
        });
    }
}

void CoopController::SetLink(CoopLink link) {
    link_ = link;
    RefreshRoomPanel();
}

CoopLink CoopController::ShownLink() const {
    const auto* host = qobject_cast<const Coop::CoopHost*>(session_.data());
    const bool waiting_server = host && host->IsOnline() && invite_.isEmpty();
    if (!joined_ || waiting_server) {
        return CoopLink::Opening;
    }
    if (server_lost_) {
        return CoopLink::ServerLost;
    }
    return link_ == CoopLink::Opening ? CoopLink::Good : link_;
}

std::vector<CoopPerson> CoopController::PeopleInRoom() const {
    std::vector<CoopPerson> people;
    const uint16_t me = session_ ? session_->LocalPeerId() : 0;
    const auto add = [&](const Coop::PeerInfo& peer) {
        const bool created = peer.peer_id == Coop::CoopHost::kHostPeerId;
        QString role;
        if (peer.peer_id == me) {
            role = created ? UiText::tr("você, criou a sala") : UiText::tr("você");
        } else if (away_peers_.contains(peer.peer_id)) {
            role = UiText::tr("reconectando…");
        } else if (created) {
            role = UiText::tr("criou a sala");
        }
        if (peer.role == Coop::PeerRole::Spectator) {
            role += (role.isEmpty() ? QString() : QStringLiteral(", ")) + UiText::tr("só assiste");
        }
        people.push_back({QString::fromStdString(peer.nick), role, peer.color_rgba, peer.peer_id,
                          peer.role == Coop::PeerRole::Spectator, session_->IsHost() && peer.peer_id != me});
    };
    if (const auto it = peers_.find(me); it != peers_.end()) {
        add(it->second);
    }
    for (const auto& [id, peer] : peers_) {
        if (id != me) {
            add(peer);
        }
    }
    return people;
}

void CoopController::RefreshRoomPanel() {
    status_button_->setVisible(session_ != nullptr);
    if (!session_) {
        room_panel_->ShowNoRoom();
        return;
    }
    const bool is_host = session_->IsHost();
    CoopRoomView view;
    view.room = joined_ ? room_name_ : QString();
    view.link = ShownLink();
    if (joined_) {
        view.people = PeopleInRoom();
    }
    view.rtt_ms = last_rtt_ms_;
    view.via = online_room_ ? server_name_ : UiText::tr("Direto, na sua rede");
    if (is_host && !online_room_) {
        view.share_label = UiText::tr("Endereços da sala");
    } else if (joined_ && !invite_.isEmpty()) {
        view.share_label = online_room_ ? UiText::tr("Copiar convite") : UiText::tr("Copiar endereço");
    }
    view.leave_label = is_host ? UiText::tr("Fechar a sala") : joined_ ? UiText::tr("Sair da sala") : UiText::tr("Cancelar");
    room_panel_->ShowRoom(view);

    const QString title = DescribeCoopLink(view.link).title;
    status_button_->setText(joined_ ? UiText::tr("%1 · %2 · pessoas: %3").arg(title, room_name_).arg(peers_.size())
                                    : title);
    if (invite_dialog_) {
        invite_dialog_->ShowPeople(view.people);
    }
}

void CoopController::RemovePerson(quint16 peer_id, bool ban) {
    const QString nick = NickOf(peer_id);
    if (ban) {
        QMessageBox box(QMessageBox::Question, UiText::tr("Banir da sala"), UiText::tr("Banir %1 desta sala?").arg(nick),
                        QMessageBox::Cancel, &window_);
        box.setTextFormat(Qt::PlainText);   // o apelido vem de outra pessoa
        box.setInformativeText(UiText::tr("A pessoa sai agora e não entra de novo enquanto esta sala estiver aberta. "
                                          "Quem usa a mesma internet que ela também não consegue entrar."));
        const auto* confirm = box.addButton(UiText::tr("Banir"), QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != confirm) {
            return;
        }
    }
    auto* host = qobject_cast<Coop::CoopHost*>(session_.data());   // a sala pode ter fechado com a pergunta aberta
    if (host && host->RemovePeer(peer_id, ban)) {
        window_.statusBar()->showMessage(ban ? UiText::tr("%1 não entra mais nesta sala.").arg(nick)
                                             : UiText::tr("Você tirou %1 da sala.").arg(nick), kRemovedMessageMs);
    }
}

void CoopController::RememberServer(bool online, const QUrl& server) {
    online_room_ = online;
    room_server_ = server;
    server_name_.clear();
    if (online) {
        CoopServerList list;
        list.Load(CoopServerList::DefaultPath());
        server_name_ = list.NameOf(server);
    }
}

void CoopController::ShowInvitation(const QString& room_id) {
    if (invite_dialog_) {
        invite_dialog_->close();
    }
    CoopInvitation invitation;
    invitation.room_id = room_id;
    invitation.room_server = room_server_;
    invitation.port = host_port_;
    invitation.has_password = room_has_password_;
    invite_dialog_ = new CoopInviteDialog(invitation, &window_);
    connect(invite_dialog_, &CoopInviteDialog::CloseRoomRequested, this, &CoopController::LeaveRoom);
    invite_dialog_->ShowPeople(PeopleInRoom());
    invite_dialog_->show();
}

} // namespace Draw
