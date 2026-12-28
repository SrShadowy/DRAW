#include "coop_room_directory.hpp"

#include "coop_protocol.hpp"
#include "coop_room_server.hpp"
#include "net_text.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <utility>

namespace Draw::Coop {

namespace {
constexpr int kTransferTimeoutMs = 90 * 1000;   // o servidor pode estar acordando
constexpr qint64 kMaxListBytes = 512 * 1024;
constexpr size_t kMaxRooms = 500;
constexpr int kHttpNotModified = 304;
constexpr int kHttpOk = 200;

bool FitsIn(const QString& text, size_t max_bytes) {
    return !text.isEmpty() && text.toUtf8().size() <= static_cast<qsizetype>(max_bytes);
}
} // namespace

bool OnlineRoom::SameVersion() const noexcept {
    return protocol == static_cast<int>(kProtocolVersion);
}

std::optional<std::vector<OnlineRoom>> ParseRoomList(const QByteArray& json) {
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root["version"].toInt() != kRoomContractVersion || !root["rooms"].isArray()) {
        return std::nullopt;
    }
    std::vector<OnlineRoom> rooms;
    for (const QJsonValue value : root["rooms"].toArray()) {
        const QJsonObject item = value.toObject();
        const auto id = ParseRoomId(item["id"].toString());
        OnlineRoom room;
        room.name = item["name"].toString();
        room.host = item["host"].toString();
        room.people = item["people"].toInt();
        room.capacity = item["capacity"].toInt();
        room.locked = item["locked"].toBool();
        room.protocol = item["protocol"].toInt();
        if (!id || !FitsIn(room.name, kMaxRoomNameBytes) || !FitsIn(room.host, kMaxNickBytes) || room.people < 0 ||
            room.capacity < 1) {
            continue;
        }
        room.id = *id;
        rooms.push_back(std::move(room));
        if (rooms.size() == kMaxRooms) {
            break;
        }
    }
    return rooms;
}

RoomDirectory::RoomDirectory(QUrl server, QObject* parent) : QObject(parent), server_(std::move(server)) {}

void RoomDirectory::SetServer(const QUrl& server) {
    if (server == server_) {
        return;
    }
    server_ = server;
    if (reply_) {
        reply_->disconnect(this);   // a resposta do servidor antigo não interessa mais
        reply_->abort();
        reply_->deleteLater();
        reply_ = nullptr;
    }
    etag_.clear();
    rooms_.clear();
    emit Updated();
}

void RoomDirectory::Refresh() {
    if (reply_) {
        return;
    }
    QUrl url = server_;
    url.setPath(QStringLiteral("/hostings"));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DRAW"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kTransferTimeoutMs);
    if (!etag_.isEmpty()) {
        request.setRawHeader("If-None-Match", etag_);
    }
    QNetworkReply* reply = network_.get(request);
    reply_ = reply;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaxListBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply_ = nullptr;
        reply->deleteLater();
        OnFinished(*reply);
    });
}

void RoomDirectory::OnFinished(QNetworkReply& reply) {
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == kHttpNotModified) {
        emit Updated();
        return;
    }
    if (status != kHttpOk || reply.error() != QNetworkReply::NoError) {
        const QString code = RoomErrorFromHttp(status);
        emit Failed(code.isEmpty() ? NetText::tr("Não foi possível falar com o servidor de salas.")
                                   : DescribeRoomError(code));
        return;
    }
    auto rooms = ParseRoomList(reply.readAll());
    if (!rooms) {
        emit Failed(DescribeRoomError(QStringLiteral("unsupported_version")));
        return;
    }
    etag_ = reply.rawHeader("ETag");
    rooms_ = std::move(*rooms);
    emit Updated();
}

} // namespace Draw::Coop
