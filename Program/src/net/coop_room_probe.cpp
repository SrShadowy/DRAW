#include "coop_room_probe.hpp"

#include <QNetworkReply>
#include <QNetworkRequest>

namespace Draw::Coop {

namespace {
constexpr int kFastRttMs = 200;
constexpr int kGoodRttMs = 400;
constexpr int kHttpOk = 200;
constexpr qint64 kMaxAnswerBytes = 1024;   // a resposta são duas linhas curtas
constexpr char kNameField[] = "SERVER:";
constexpr char kHealthField[] = "HEALTH:";
constexpr char kHealthyWord[] = "ok";
} // namespace

std::optional<ServerHealth> ParseHealth(const QByteArray& body) {
    const QString text = QString::fromUtf8(body).trimmed();
    if (text.compare(QLatin1String(kHealthyWord), Qt::CaseInsensitive) == 0) {
        return ServerHealth{{}, true};
    }
    ServerHealth health;
    bool recognized = false;
    for (const QString& line : text.split('\n')) {
        if (line.startsWith(QLatin1String(kNameField))) {
            health.name = line.mid(static_cast<qsizetype>(sizeof(kNameField)) - 1).trimmed();
        } else if (line.startsWith(QLatin1String(kHealthField))) {
            const QString word = line.mid(static_cast<qsizetype>(sizeof(kHealthField)) - 1).trimmed();
            health.healthy = word.compare(QLatin1String(kHealthyWord), Qt::CaseInsensitive) == 0;
            recognized = true;
        }
    }
    return recognized ? std::optional(health) : std::nullopt;
}

RoomServerProbe::RoomServerProbe(QObject* parent, ProbeTimeouts timeouts) : QObject(parent), timeouts_(timeouts) {}

RoomServerProbe::~RoomServerProbe() {
    // Fechar a janela abandona as consultas; o aviso de fim não pode chegar aqui já destruído.
    for (QNetworkReply* reply : network_.findChildren<QNetworkReply*>()) {
        reply->disconnect(this);
    }
}

RoomServerProbe::State RoomServerProbe::Classify(int rtt_ms) noexcept {
    if (rtt_ms < kFastRttMs) {
        return State::Fast;
    }
    return rtt_ms < kGoodRttMs ? State::Good : State::Slow;
}

RoomServerProbe::State RoomServerProbe::StateOf(const QUrl& server) const {
    const auto it = states_.find(server);
    return it == states_.end() ? State::Testing : it->second;
}

void RoomServerProbe::Measure(const QUrl& server) {
    if (states_.try_emplace(server, State::Testing).second) {
        Ask(server, false);
    }
}

void RoomServerProbe::Forget(const QUrl& server) {
    states_.erase(server);
    healths_.erase(server);
}

std::optional<ServerHealth> RoomServerProbe::HealthOf(const QUrl& server) const {
    const auto it = healths_.find(server);
    return it == healths_.end() ? std::nullopt : std::optional(it->second);
}

void RoomServerProbe::Ask(const QUrl& server, bool second) {
    QUrl url = server;
    url.setPath(QStringLiteral("/health"));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DRAW"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setTransferTimeout(timeouts_.give_up_ms);
    QElapsedTimer clock;
    clock.start();
    QNetworkReply* reply = network_.get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaxAnswerBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, server, reply, second, clock]() {
        reply->deleteLater();
        OnFinished(server, *reply, second, static_cast<int>(clock.elapsed()));
    });
    if (!second) {
        QTimer::singleShot(timeouts_.waking_ms, reply, [this, server, reply]() {
            if (!reply->isFinished() && StateOf(server) == State::Testing) {
                Set(server, State::Waking);
            }
        });
    }
}

void RoomServerProbe::OnFinished(const QUrl& server, QNetworkReply& reply, bool second, int elapsed_ms) {
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply.error() != QNetworkReply::NoError || status != kHttpOk) {
        Set(server, State::Silent);
        return;
    }
    const auto health = ParseHealth(reply.readAll());
    if (health && states_.contains(server)) {
        healths_[server] = *health;
    }
    if (health && !health->healthy) {
        Set(server, State::Silent);   // ele mesmo diz que não está bem
    } else if (second) {
        Set(server, Classify(elapsed_ms));
    } else if (states_.contains(server)) {
        Ask(server, true);
    }
}

void RoomServerProbe::Set(const QUrl& server, State state) {
    const auto it = states_.find(server);
    if (it != states_.end() && it->second != state) {
        it->second = state;
        emit Changed(server);
    }
}

} // namespace Draw::Coop
