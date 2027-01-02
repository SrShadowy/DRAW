#include "coop_room_listener.hpp"

#include "coop_protocol.hpp"
#include "coop_room_server.hpp"
#include "coop_room_transport.hpp"
#include "coop_web_socket.hpp"
#include "net_text.hpp"

#include <QCoreApplication>
#include <algorithm>
#include <utility>

namespace Draw::Coop {

namespace {
constexpr int kAliveIntervalMs = 60 * 1000;   // o contrato pede um sinal por minuto
constexpr int kRetryBaseMs = 1000;
constexpr int kRetryMaxMs = 30 * 1000;
constexpr int kMaxRetryDoublings = 5;
// Criando a sala: cobre o servidor acordando. Depois de criada, tenta enquanto a sala viver.
constexpr qint64 kCreateDeadlineMs = 120 * 1000;
// Fechar a sala derruba os canais na hora. O aviso de "sala encerrada" precisa chegar antes.
constexpr int kFarewellMs = 1000;
// Na despedida do controle: outra conexão, com a chave de dono, ficou com a sala.
constexpr int kGoodbyeReplaced = 1008;

// Repetir não adianta: o servidor já deu a resposta final.
bool IsFinalRefusal(const QString& code) {
    return code == QStringLiteral("room_removed") || code == QStringLiteral("unsupported_version") ||
           code == QStringLiteral("bad_request") || code == kRoomReplaced;
}
} // namespace

RoomListener::RoomListener(QUrl server, OnlineRoomInfo info) : server_(std::move(server)), info_(std::move(info)) {
    alive_timer_.setInterval(kAliveIntervalMs);
    connect(&alive_timer_, &QTimer::timeout, this, [this]() {
        if (control_) {
            control_->SendText(EncodeRoomMessage({{"type", "alive"}}));
        }
    });
    retry_timer_.setSingleShot(true);
    connect(&retry_timer_, &QTimer::timeout, this, &RoomListener::OpenControl);
}

RoomListener::~RoomListener() {
    Close();
}

bool RoomListener::Listen(QString& error) {
    if (!server_.isValid() || server_.host().isEmpty()) {
        error = NetText::tr("O endereço do servidor de salas é inválido.");
        return false;
    }
    listening_ = true;
    trying_since_.start();
    OpenControl();
    return true;
}

void RoomListener::OpenControl() {
    refusal_.clear();
    control_ = new WebSocketLink(RoomSocketUrl(server_, QStringLiteral("/host")), this);
    connect(control_, &WebSocketLink::Opened, this, [this]() {
        QJsonObject create{{"type", "create"},        {"version", kRoomContractVersion},
                           {"name", info_.name},      {"host", info_.host},
                           {"capacity", info_.capacity}, {"locked", info_.locked},
                           {"listed", info_.listed},  {"protocol", static_cast<int>(kProtocolVersion)},
                           {"goodbye", true}};
        if (!id_.isEmpty()) {
            create["id"] = id_;
            create["owner_key"] = owner_key_;
        }
        control_->SendText(EncodeRoomMessage(create));
    });
    connect(control_, &WebSocketLink::TextReceived, this, &RoomListener::OnText);
    connect(control_, &WebSocketLink::Closed, this, &RoomListener::OnControlClosed);
    control_->Open();
}

void RoomListener::OnText(const QByteArray& text) {
    const QJsonObject message = DecodeRoomMessage(text);
    const QString type = message["type"].toString();
    if (type == QStringLiteral("created")) {
        const auto id = ParseRoomId(message["id"].toString());
        if (!id) {
            GiveUp(DescribeRoomError(QStringLiteral("bad_request")));
            return;
        }
        id_ = *id;
        owner_key_ = message["owner_key"].toString();
        attempts_ = 0;
        alive_timer_.start();
        emit RoomReady(id_);
    } else if (type == QStringLiteral("knock")) {
        Answer(message["ticket"].toString(), message["visitor"].toString());
    } else if (type == QStringLiteral("error")) {
        refusal_ = message["code"].toString();
        control_->HangUp();
    } else if (IsGoodbye(message)) {
        if (message["code"].toInt() == kGoodbyeReplaced) {
            refusal_ = kRoomReplaced;   // voltar seria tirar a sala da outra, que voltaria também
        }
        control_->HangUp();
    }
}

void RoomListener::Answer(const QString& ticket, const QString& visitor) {
    // Sala cheia mais quem ainda está provando a senha; além disso é abuso.
    constexpr size_t kMaxPending = 2 * kMaxPeers;
    std::erase_if(pending_, [](const QPointer<RoomTransport>& waiting) { return waiting.isNull(); });
    if (ticket.isEmpty() || pending_.size() >= kMaxPending) {
        return;
    }
    RoomTransport* transport = RoomTransport::ForHost(server_, ticket, visitor);
    transport->setParent(this);   // até alguém levar
    pending_.push_back(transport);
    connect(transport, &CoopTransport::Opened, this, &CoopListener::Arrived);
    connect(transport, &CoopTransport::Closed, this, [transport]() { transport->deleteLater(); });
    transport->Open();
}

CoopTransport* RoomListener::TakePending() {
    const auto ready = std::find_if(pending_.begin(), pending_.end(), [](const QPointer<RoomTransport>& waiting) {
        return waiting && waiting->IsOpen();
    });
    if (ready == pending_.end()) {
        return nullptr;
    }
    RoomTransport* transport = *ready;
    pending_.erase(ready);
    transport->disconnect(this);
    transport->setParent(nullptr);
    answered_someone_ = true;
    return transport;
}

void RoomListener::OnControlClosed() {
    const QString http_refusal = RoomErrorFromHttp(control_->HttpStatus());
    const QString code = refusal_.isEmpty() ? http_refusal : refusal_;
    const QString error = control_->ErrorText();
    control_->deleteLater();
    control_ = nullptr;
    alive_timer_.stop();
    if (!listening_) {
        return;
    }
    const bool never_created = id_.isEmpty();
    // 503 também é o que a hospedagem responde enquanto acorda: esse vale insistir.
    const bool refused_now = never_created && !refusal_.isEmpty();
    if (IsFinalRefusal(code) || refused_now) {
        GiveUp(DescribeRoomError(code));
        return;
    }
    if (never_created && trying_since_.elapsed() >= kCreateDeadlineMs) {
        GiveUp(NetText::tr("Não foi possível falar com o servidor de salas. ") +
               (code.isEmpty() ? error : DescribeRoomError(code)));
        return;
    }
    if (code == QStringLiteral("owner_key_invalid")) {
        id_.clear();   // o servidor não reconhece mais a sala: nasce outra, com convite novo
        owner_key_.clear();
        trying_since_.restart();
    }
    if (attempts_ == 0 && !never_created) {
        emit Interrupted();
    }
    retry_timer_.start(std::min(kRetryMaxMs, kRetryBaseMs << std::min(attempts_, kMaxRetryDoublings)));
    ++attempts_;
}

void RoomListener::GiveUp(const QString& reason) {
    Close();
    emit Failed(reason);
}

void RoomListener::Close() {
    if (!listening_) {
        return;
    }
    listening_ = false;
    alive_timer_.stop();
    retry_timer_.stop();
    for (const QPointer<RoomTransport>& waiting : pending_) {
        if (waiting) {
            waiting->disconnect(this);
            waiting->Abort();
            waiting->deleteLater();
        }
    }
    pending_.clear();
    if (!control_) {
        return;
    }
    // A despedida sobrevive a este objeto, que costuma ser destruído logo depois.
    WebSocketLink* link = control_;
    control_ = nullptr;
    link->disconnect(this);
    link->setParent(QCoreApplication::instance());
    connect(link, &WebSocketLink::Closed, link, &QObject::deleteLater);
    const auto farewell = [link]() {
        link->SendText(EncodeRoomMessage({{"type", "close"}}));
        link->Finish();
    };
    if (answered_someone_ && !QCoreApplication::closingDown()) {
        QTimer::singleShot(kFarewellMs, link, farewell);
    } else {
        farewell();
    }
    QTimer::singleShot(kFarewellMs + kCloseGraceMs, link, &WebSocketLink::Abort);
}

} // namespace Draw::Coop
