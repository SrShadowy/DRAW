// F14 — broadcast sem reencodificar o quadro por peer.
// Baseline: CoopHost::Broadcast/BroadcastEdit chamam conn->Send() uma vez por peer, e Send()
// faz EncodeFrame() (alocacao + copia integral do payload) para cada um. O quadro e identico
// para todos: basta codificar UMA vez e escrever o mesmo buffer nos N sockets.

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 15000;
constexpr char kPassword[] = "tinta";
constexpr int kPeers = 4;

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        if (t.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(5);
    }
    return true;
}

SessionTimeouts QuietTimeouts() {
    SessionTimeouts t;
    t.ping_interval_ms = 60000;   // sem Ping durante a medicao
    return t;
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    bool rtt_measured = false;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        // O RTT inicial chega no Pong do anfitrião: quando ele chega, o anfitrião já processou o
        // Ready e mandou o Ping e o Pong da entrada (codificados por conexão, fora da medição).
        QObject::connect(client.get(), &CoopClient::networkLatencyUpdated,
                         [this](int, int) { rtt_measured = true; });
    }
    void Join(uint16_t port, const std::string& nick) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        cfg.timeouts = QuietTimeouts();
        client->Connect(cfg);
        // Entrada concluída dos dois lados, não só o `joined` do convidado.
        assert(WaitUntil([this]() { return joined && rtt_measured; }));
    }
};

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    auto doc = std::make_shared<Canvas>(400, 300, 300.0);
    CoopHost host;
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = RoomMode::Free;
    cfg.document = doc;
    cfg.timeouts = QuietTimeouts();
    QString error;
    assert(host.Start(cfg, error));

    std::vector<std::unique_ptr<Guest>> guests;
    for (int i = 0; i < kPeers; ++i) {
        auto g = std::make_unique<Guest>();
        g->Join(host.ServerPort(), "Convidado" + std::to_string(i));
        guests.push_back(std::move(g));
    }
    assert(host.ConnectionCount() == static_cast<size_t>(kPeers));

    // Um unico broadcast: SetRoomMode -> BroadcastEdit(RoomSettings).
    const size_t before = host.PeerEncodeCount();
    host.SetRoomMode(RoomMode::HostOnly);
    const bool delivered = WaitUntil([&]() {
        for (const auto& g : guests) {
            if (g->client->Mode() != RoomMode::HostOnly) {
                return false;
            }
        }
        return true;
    }, 2000);
    const size_t after = host.PeerEncodeCount();

    std::cout << "broadcast para " << kPeers << " peers: entregue=" << delivered
              << ", quadros codificados pelas conexoes=" << (after - before) << std::endl;
    assert(delivered);                       // comportamento preservado
    assert(after - before == 0);              // nenhuma codificacao por peer

    host.Leave();
    std::cout << "CoopBroadcast: todos os testes passaram." << std::endl;
    return 0;
}
