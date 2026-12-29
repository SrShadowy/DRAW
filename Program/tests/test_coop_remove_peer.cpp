// F66 — tirar alguém da sala, com anfitrião e convidados de verdade (TCP em 127.0.0.1):
//  - quem é expulso fica sabendo, não volta sozinho e pode entrar de novo com o convite;
//  - vale também para quem caiu e está voltando: a volta recebe a recusa;
//  - com banimento ninguém novo entra daquele endereço, mas quem já estava na sala fica, e volta de
//    uma queda normalmente.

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

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 8000;
constexpr int kReconnectBaseMs = 30;
constexpr int kReconnectMaxMs = 200;
constexpr int kQuietMs = 500;   // mais de duas tentativas de reconexão
constexpr char kPassword[] = "tinta";

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    return DrawTest::WaitFor(condition, timeout_ms);
}

struct Guest {
    CoopClient client;
    bool joined = false;
    bool ready = false;
    int left = 0;
    QString end_reason;

    Guest(const CoopHost& host, const std::string& nick) {
        QObject::connect(&client, &CoopClient::joined, &client, [this]() { joined = true; });
        QObject::connect(&client, &CoopClient::networkLatencyUpdated, &client, [this](int, int) { ready = true; });
        QObject::connect(&client, &CoopSession::remotePeerLeft, &client, [this](quint16) { ++left; });
        QObject::connect(&client, &CoopSession::ended, &client, [this](const QString& reason) { end_reason = reason; });
        ClientConfig config;
        config.host = "127.0.0.1";
        config.port = host.ServerPort();
        config.nick = nick;
        config.password = kPassword;
        config.timeouts.reconnect_base_ms = kReconnectBaseMs;
        config.timeouts.reconnect_max_ms = kReconnectMaxMs;
        client.Connect(config);
    }
    void WaitJoined() {
        const bool in = WaitUntil([this]() { return joined && ready; });
        assert(in);
        (void)in;
    }
    void WaitEnded(RejectReason reason) {
        const bool out = WaitUntil([this]() { return !end_reason.isEmpty(); });
        assert(out && end_reason == DescribeReject(reason));
        (void)out;
    }
};

struct Room {
    CoopHost host;
    int left = 0;

    Room() {
        HostConfig config;
        config.room_name = "Sala";
        config.nick = "Anfitriao";
        config.password = kPassword;
        config.bind_address = QHostAddress::LocalHost;
        config.port = 0;
        config.document = std::make_shared<Canvas>(300, 200, 300.0);
        QObject::connect(&host, &CoopSession::remotePeerLeft, &host, [this](quint16) { ++left; });
        QString error;
        const bool started = host.Start(config, error);
        assert(started);
        (void)started;
    }
};

void TestRemove() {
    std::cout << "[1] expulso: sai na hora, fica sabendo, não volta sozinho e pode entrar de novo" << std::endl;
    Room room;
    Guest ana(room.host, "ana");
    ana.WaitJoined();
    Guest bia(room.host, "bia");
    bia.WaitJoined();
    assert(!room.host.RemovePeer(CoopHost::kHostPeerId, false) && !room.host.RemovePeer(99, false));

    const uint16_t id = ana.client.LocalPeerId();
    assert(room.host.RemovePeer(id, false));
    assert(room.host.Peers().size() == 2 && room.left == 1);
    assert(!room.host.RemovePeer(id, false));   // já não está
    ana.WaitEnded(RejectReason::Removed);
    const bool told = WaitUntil([&]() { return bia.left == 1 && bia.client.Peers().size() == 2; });
    assert(told);
    DrawTest::PumpEventsFor(kQuietMs);
    assert(room.host.Peers().size() == 2 && room.left == 1 && !ana.client.IsActive());
    assert(room.host.SuspendedCount() == 0);

    Guest again(room.host, "ana");
    again.WaitJoined();
    assert(room.host.Peers().size() == 3);
}

void TestRemoveWhileReconnecting() {
    std::cout << "[2] expulso enquanto reconectava: a volta é recusada" << std::endl;
    Room room;
    Guest ana(room.host, "ana");
    ana.WaitJoined();
    const uint16_t id = ana.client.LocalPeerId();
    room.host.DebugDropPeer(id);
    const bool away = WaitUntil([&]() { return room.host.SuspendedCount() == 1; });
    assert(away);
    assert(room.host.RemovePeer(id, false));
    assert(room.host.SuspendedCount() == 0 && room.host.Peers().size() == 1);
    ana.WaitEnded(RejectReason::Removed);
    assert(room.host.Peers().size() == 1);
}

void TestBan() {
    std::cout << "[3] banido: ninguém novo entra de lá, e quem já estava fica" << std::endl;
    Room room;
    Guest ana(room.host, "ana");
    ana.WaitJoined();
    Guest bia(room.host, "bia");
    bia.WaitJoined();
    assert(room.host.RemovePeer(ana.client.LocalPeerId(), true));
    ana.WaitEnded(RejectReason::Banned);

    Guest other_name(room.host, "outra");
    other_name.WaitEnded(RejectReason::Banned);
    assert(!other_name.joined && room.host.Peers().size() == 2);

    room.host.DebugDropPeer(bia.client.LocalPeerId());
    const bool away = WaitUntil([&]() { return room.host.SuspendedCount() == 1; });
    assert(away);
    const bool back = WaitUntil([&]() { return room.host.SuspendedCount() == 0; });
    assert(back && bia.end_reason.isEmpty() && room.host.Peers().size() == 2);
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestRemove();
    TestRemoveWhileReconnecting();
    TestBan();
    std::cout << "CoopRemovePeer: OK" << std::endl;
    return 0;
}
