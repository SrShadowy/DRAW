#include "coop_room_server.hpp"

#include "../io/user_settings_rooms_io.hpp"
#include "net_text.hpp"

#include <QHostAddress>
#include <QJsonDocument>

namespace Draw::Coop {

namespace {
// O servidor de fábrica. A pessoa troca pelo dela em Conexão
constexpr char kDefaultServer[] = "https://draw-zmas.onrender.com";
constexpr char kServerVariable[] = "DRAW_ROOM_SERVER";
constexpr char kIdAlphabet[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
constexpr QLatin1Char kServerMark('@');
constexpr qsizetype kIdLength = 8;
constexpr qsizetype kIdGroup = 4;
constexpr int kHttpTooManyRequests = 429;
constexpr int kHttpUnavailable = 503;
constexpr int kHttpPort = 80;
constexpr int kHttpsPort = 443;

// Endereço que não tem certificado: sem nada na frente, vale http.
bool IsBareAddress(const QString& host) {
    return host == QStringLiteral("localhost") || !QHostAddress(host).isNull();
}
} // namespace

QUrl RoomServerUrl(const QString& chosen) {
    if (const auto server = ParseRoomServer(chosen)) {
        return *server;
    }
    const auto other = ParseRoomServer(qEnvironmentVariable(kServerVariable));
    return other ? *other : QUrl(QString::fromLatin1(kDefaultServer));
}

std::optional<QUrl> ParseRoomServer(const QString& text) {
    const QString typed = text.trimmed();
    const QString https = QStringLiteral("https://");
    QUrl url(typed.contains(QStringLiteral("://")) ? typed : https + typed);
    if (!typed.contains(QStringLiteral("://")) && IsBareAddress(url.host())) {
        url.setScheme(QStringLiteral("http"));
    }
    const bool secure = url.scheme() == QStringLiteral("https");
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (!secure && url.scheme() != QStringLiteral("http"))) {
        return std::nullopt;
    }
    // Só servidor e porta: os caminhos são do contrato, e a pessoa pode colar o link de /status.
    QUrl server;
    server.setScheme(url.scheme());
    server.setHost(url.host());
    if (url.port() != (secure ? kHttpsPort : kHttpPort)) {
        server.setPort(url.port());
    }
    const bool fits = server.toEncoded().size() <= static_cast<qsizetype>(kMaxRoomServerBytes);
    return fits ? std::optional(server) : std::nullopt;
}

QString FormatRoomServer(const QUrl& server) {
    const QString full = QString::fromLatin1(server.toEncoded());
    const QString https = QStringLiteral("https://");
    return full.startsWith(https) && !IsBareAddress(server.host()) ? full.mid(https.size()) : full;
}

QUrl RoomSocketUrl(const QUrl& server, const QString& path) {
    QUrl url = server;
    url.setScheme(server.scheme() == QStringLiteral("http") ? QStringLiteral("ws") : QStringLiteral("wss"));
    url.setPath(path);
    return url;
}

std::optional<QString> ParseRoomId(const QString& text) {
    const QString alphabet = QString::fromLatin1(kIdAlphabet);
    QString id;
    for (const QChar c : text.toUpper()) {
        if (c == QLatin1Char('-') || c.isSpace()) {
            continue;
        }
        if (!alphabet.contains(c)) {
            return std::nullopt;
        }
        id += c;
    }
    return id.size() == kIdLength ? std::optional(id) : std::nullopt;
}

std::optional<RoomInvite> ParseInvite(const QString& text) {
    const qsizetype at = text.indexOf(kServerMark);
    const auto room_id = ParseRoomId(at < 0 ? text : text.left(at));
    const auto server = at < 0 ? std::optional(RoomServerUrl()) : ParseRoomServer(text.mid(at + 1));
    if (!room_id || !server) {
        return std::nullopt;
    }
    return RoomInvite{*room_id, *server};
}

QString FormatInvite(const QString& room_id, const QUrl& server) {
    const QString id = room_id.left(kIdGroup) + QLatin1Char('-') + room_id.mid(kIdGroup);
    return server == RoomServerUrl() ? id : id + kServerMark + FormatRoomServer(server);
}

QByteArray EncodeRoomMessage(const QJsonObject& message) {
    return QJsonDocument(message).toJson(QJsonDocument::Compact);
}

QJsonObject DecodeRoomMessage(const QByteArray& text) {
    return QJsonDocument::fromJson(text).object();
}

bool IsGoodbye(const QJsonObject& message) {
    return message["type"] == QStringLiteral("goodbye");
}

QString DescribeRoomError(const QString& code) {
    if (code == QStringLiteral("room_not_found")) {
        return NetText::tr("Esse convite não vale mais: a sala fechou ou não existe.");
    }
    if (code == QStringLiteral("room_full")) {
        return NetText::tr("A sala está cheia.");
    }
    if (code == QStringLiteral("host_unavailable")) {
        return NetText::tr("O anfitrião não respondeu. Tente de novo daqui a pouco.");
    }
    if (code == QStringLiteral("room_removed")) {
        return NetText::tr("A sala foi retirada do ar pelo administrador do servidor.");
    }
    if (code == kRoomReplaced) {
        return NetText::tr("Outra conexão assumiu esta sala no servidor.");
    }
    if (code == QStringLiteral("rate_limited")) {
        return NetText::tr("Muitas tentativas desta internet. Espere um minuto e tente de novo.");
    }
    if (code == QStringLiteral("server_full")) {
        return NetText::tr("O servidor de salas está cheio ou fora do ar. Tente mais tarde.");
    }
    if (code == QStringLiteral("unsupported_version")) {
        return NetText::tr("O servidor de salas mudou. Atualize o DRAW para usar as salas online.");
    }
    return NetText::tr("O servidor de salas recusou o pedido (%1).").arg(code);
}

QString RoomErrorFromHttp(int status) {
    if (status == kHttpTooManyRequests) {
        return QStringLiteral("rate_limited");
    }
    return status == kHttpUnavailable ? QStringLiteral("server_full") : QString();
}

} // namespace Draw::Coop
