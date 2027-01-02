#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QUrl>
#include <optional>

namespace Draw::Coop {

// O servidor de salas online (projeto draw_server, docs/CONTRATO.md).
inline constexpr int kRoomContractVersion = 1;

// O servidor escolhido pela pessoa; vazio ou inválido = o padrão do DRAW. DRAW_ROOM_SERVER troca o
// padrão (testes e desenvolvimento).
[[nodiscard]] QUrl RoomServerUrl(const QString& chosen = {});
// O endereço de um servidor como a pessoa digita: "salas.exemplo.com" vale https, e um IP sem nada na
// frente vale http (não há certificado para IP). nullopt se não der para usar.
[[nodiscard]] std::optional<QUrl> ParseRoomServer(const QString& text);
// O texto curto que ParseRoomServer lê de volta como o mesmo servidor.
[[nodiscard]] QString FormatRoomServer(const QUrl& server);
// O mesmo servidor em ws:// ou wss://, no caminho pedido.
[[nodiscard]] QUrl RoomSocketUrl(const QUrl& server, const QString& path);

// ID da sala. Aceita traço, espaço e minúsculas; nullopt se não for um.
[[nodiscard]] std::optional<QString> ParseRoomId(const QString& text);

// O convite: "KXPT-7M2Q" no servidor padrão, "KXPT-7M2Q@salas.exemplo.com" em outro. Assim quem
// recebe entra sem mexer no servidor dele.
struct RoomInvite {
    QString room_id;
    QUrl server;
};
[[nodiscard]] std::optional<RoomInvite> ParseInvite(const QString& text);
[[nodiscard]] QString FormatInvite(const QString& room_id, const QUrl& server);

// Motivo nosso, não do contrato: o anfitrião recebeu a despedida com 1008.
inline constexpr QLatin1StringView kRoomReplaced{"room_replaced"};

[[nodiscard]] QByteArray EncodeRoomMessage(const QJsonObject& message);
// Vazio se não for um objeto JSON.
[[nodiscard]] QJsonObject DecodeRoomMessage(const QByteArray& text);
// A despedida do servidor em texto: atrás da hospedagem, o Close dele só chegaria uns 20 s depois.
[[nodiscard]] bool IsGoodbye(const QJsonObject& message);
// Texto para o código de erro do contrato.
[[nodiscard]] QString DescribeRoomError(const QString& code);
// O código do contrato que equivale à recusa HTTP, ou vazio.
[[nodiscard]] QString RoomErrorFromHttp(int status);

} // namespace Draw::Coop
