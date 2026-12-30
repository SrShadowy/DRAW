#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <map>
#include <optional>

class QNetworkReply;

namespace Draw::Coop {

// Quanto tempo se espera um servidor de salas responder. Testes encurtam.
struct ProbeTimeouts {
    int waking_ms = 3000;          // passou disto: deve estar dormindo e acordando
    int give_up_ms = 75 * 1000;    // o plano grátis de uma hospedagem leva até 1 minuto
};

// O texto do `/health`: uma linha "SERVER: nome" e outra "HEALTH: OK". Servidor antigo responde só "ok".
struct ServerHealth {
    QString name;          // como veio, sem limpar; vazio = não disse
    bool healthy = false;
};
// nullopt = não é resposta de um servidor de salas do DRAW.
[[nodiscard]] std::optional<ServerHealth> ParseHealth(const QByteArray& body);

// Mede se os servidores de salas respondem e em quanto tempo (`GET /health` do contrato). São duas
// consultas: a primeira abre a conexão, a segunda dá o tempo de ida e volta.
class RoomServerProbe final : public QObject {
    Q_OBJECT

public:
    enum class State { Testing, Waking, Fast, Good, Slow, Silent };

    explicit RoomServerProbe(QObject* parent = nullptr, ProbeTimeouts timeouts = {});
    ~RoomServerProbe() override;

    // Começa a medir, se ainda não mediu.
    void Measure(const QUrl& server);
    void Forget(const QUrl& server);
    [[nodiscard]] State StateOf(const QUrl& server) const;
    // O que o servidor disse de si. nullopt = ainda não respondeu, ou não é um servidor do DRAW.
    [[nodiscard]] std::optional<ServerHealth> HealthOf(const QUrl& server) const;
    [[nodiscard]] static State Classify(int rtt_ms) noexcept;

signals:
    void Changed(const QUrl& server);

private:
    void Ask(const QUrl& server, bool second);
    void OnFinished(const QUrl& server, QNetworkReply& reply, bool second, int elapsed_ms);
    void Set(const QUrl& server, State state);

    ProbeTimeouts timeouts_;
    QNetworkAccessManager network_;
    std::map<QUrl, State> states_;
    std::map<QUrl, ServerHealth> healths_;
};

} // namespace Draw::Coop
