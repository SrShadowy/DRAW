// Draw Coop — as duas pistas de envio da conexão (CoopConnection), com dois sockets de verdade em
// 127.0.0.1. Os quadros comuns chegam inteiros e na ordem em que foram enviados, mesmo os grandes
// (que viajam em pedaços); um quadro urgente enviado depois de um quadro grande chega antes dele;
// sem política de urgência tudo sai em ordem; fechar a conexão não perde o que esperava na fila; e
// um pedaço inválido derruba a conexão sem entregar nada.

#include "event_wait.hpp"
#include "net/coop_connection.hpp"
#include "net/coop_reliable.hpp"
#include "net/coop_tcp_transport.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 10000;
constexpr size_t kBigPayload = 300 * 1024;    // vários pedaços
constexpr size_t kHugePayload = 900 * 1024;   // perto do teto de um quadro
constexpr uint32_t kFillMul = 2654435761u;
constexpr int kFillShift = 11;

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        if (t.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(2);
    }
    return true;
}

// Conteúdo sem repetição: um pedaço trocado de lugar ou cortado muda o resultado.
Bytes Payload(size_t size, uint32_t seed) {
    Bytes bytes(size);
    for (size_t i = 0; i < size; ++i) {
        bytes[i] = static_cast<uint8_t>(((static_cast<uint32_t>(i) + seed) * kFillMul) >> kFillShift);
    }
    return bytes;
}

// Dois lados ligados por TCP local. `received` guarda o que chegou em `b`, na ordem de chegada.
struct Link {
    QTcpServer server;
    std::unique_ptr<CoopConnection> a;   // quem envia
    std::unique_ptr<CoopConnection> b;   // quem recebe
    std::vector<Frame> received;
    bool b_closed = false;
    QTcpSocket* raw_sender = nullptr;    // no lugar de `a`, para mandar bytes crus

    explicit Link(bool raw = false) {
        const bool listening = server.listen(QHostAddress::LocalHost, 0);
        assert(listening);
        auto* out = new QTcpSocket();
        if (raw) {
            raw_sender = out;
        } else {
            a = std::make_unique<CoopConnection>(new TcpTransport(out), [](const Frame&) {}, []() {});
        }
        out->connectToHost(QHostAddress::LocalHost, server.serverPort());
        assert(WaitUntil([&]() { return server.hasPendingConnections(); }));
        b = std::make_unique<CoopConnection>(
            new TcpTransport(server.nextPendingConnection()), [this](const Frame& frame) { received.push_back(frame); },
            [this]() { b_closed = true; });
        assert(WaitUntil([&]() { return out->state() == QAbstractSocket::ConnectedState; }));
    }
    ~Link() {
        if (raw_sender) {
            raw_sender->abort();
            raw_sender->deleteLater();
        }
    }
};

void TestOrderAndFragments() {
    std::cout << "[ordem] quadros comuns chegam inteiros e em ordem, pequenos e grandes\n";
    Link link;
    const std::vector<Bytes> sent = {Payload(40, 1), Payload(kBigPayload, 2), Payload(0, 3), Payload(kHugePayload, 4),
                                     Payload(17, 5)};
    for (const Bytes& payload : sent) {
        link.a->Send(MsgType::CommitTile, payload);
    }
    assert(link.a->BytesToWrite() > static_cast<qint64>(kHugePayload));   // quase tudo ainda espera
    assert(WaitUntil([&]() { return link.received.size() == sent.size(); }));
    for (size_t i = 0; i < sent.size(); ++i) {
        assert(link.received[i].type == MsgType::CommitTile && link.received[i].payload == sent[i]);
    }
    assert(WaitUntil([&]() { return link.a->BytesToWrite() == 0; }));
}

void TestUrgentGoesAhead() {
    std::cout << "[urgente] cursor e ping enviados depois de um quadro grande chegam antes dele\n";
    Link link;
    link.a->SetUrgentPolicy(&IsUrgentFromHost);
    link.a->Send(MsgType::CommitTile, Payload(kBigPayload, 7));
    link.a->Send(MsgType::LayerChecksum, Payload(8, 8));   // comum: fica atrás do grande
    link.a->Send(MsgType::Cursor, Payload(12, 9));
    link.a->SendFrame(std::make_shared<const Bytes>(EncodeFrame(MsgType::Ping, Payload(8, 10))));
    assert(WaitUntil([&]() { return link.received.size() == 4; }));
    assert(link.received[0].type == MsgType::Cursor && link.received[0].payload == Payload(12, 9));
    assert(link.received[1].type == MsgType::Ping && link.received[1].payload == Payload(8, 10));
    assert(link.received[2].type == MsgType::CommitTile && link.received[2].payload == Payload(kBigPayload, 7));
    assert(link.received[3].type == MsgType::LayerChecksum);

    // Quem é urgente em cada sentido: a prévia do traço só do anfitrião; o checksum, nunca.
    assert(IsUrgentFromHost(MsgType::StrokePoints) && !IsUrgentFromGuest(MsgType::StrokePoints));
    assert(IsUrgentFromGuest(MsgType::Cursor) && IsUrgentFromGuest(MsgType::Pong));
    assert(!IsUrgentFromHost(MsgType::LayerChecksum) && !IsUrgentFromHost(MsgType::CommitTile));
    assert(FrameTypeOf(EncodeFrame(MsgType::Cursor, {})) == MsgType::Cursor);
}

void TestNoPolicyKeepsOrder() {
    std::cout << "[sem politica] sem dizer o que é urgente, tudo sai na ordem de envio\n";
    Link link;
    link.a->Send(MsgType::CommitTile, Payload(kBigPayload, 11));
    link.a->Send(MsgType::Cursor, Payload(12, 12));
    assert(WaitUntil([&]() { return link.received.size() == 2; }));
    assert(link.received[0].type == MsgType::CommitTile && link.received[1].type == MsgType::Cursor);
}

void TestCloseSendsWhatWaited() {
    std::cout << "[fechar] fechar a conexão ainda entrega o que esperava na fila\n";
    Link link;
    link.a->Send(MsgType::CommitTile, Payload(kHugePayload, 13));
    link.a->Send(MsgType::Reject, Payload(3, 14));
    link.a->Close();
    assert(WaitUntil([&]() { return link.b_closed; }));
    assert(link.received.size() == 2);
    assert(link.received[0].payload == Payload(kHugePayload, 13) && link.received[1].type == MsgType::Reject);
}

void SendRaw(QTcpSocket& socket, const Bytes& frame) {
    socket.write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
}

Bytes Fragment(uint8_t last, const Bytes& part) {
    Bytes payload{last};
    payload.insert(payload.end(), part.begin(), part.end());
    return EncodeFrame(MsgType::Fragment, payload);
}

void TestBadFragmentsDropTheLink() {
    std::cout << "[invalido] pedaço inválido derruba a conexão sem entregar nada\n";
    const Bytes inner = EncodeFrame(MsgType::Cursor, Payload(12, 15));
    {   // caminho bom, à mão: dois pedaços de um quadro pequeno
        Link link(/*raw=*/true);
        const auto half = inner.begin() + static_cast<std::ptrdiff_t>(inner.size() / 2);
        SendRaw(*link.raw_sender, Fragment(0, Bytes(inner.begin(), half)));
        SendRaw(*link.raw_sender, Fragment(1, Bytes(half, inner.end())));
        assert(WaitUntil([&]() { return link.received.size() == 1; }));
        assert(link.received[0].type == MsgType::Cursor && !link.b_closed);
    }
    const std::vector<Bytes> bad = {
        Fragment(2, inner),                                              // marca desconhecida
        EncodeFrame(MsgType::Fragment, Bytes{1}),                        // sem bytes
        Fragment(1, Bytes(inner.begin(), inner.end() - 1)),              // quadro cortado
        Fragment(1, Fragment(1, inner)),                                 // pedaço dentro de pedaço
        Fragment(1, [&]() { Bytes two = inner; two.insert(two.end(), inner.begin(), inner.end()); return two; }()),
    };
    for (const Bytes& frame : bad) {
        Link link(/*raw=*/true);
        SendRaw(*link.raw_sender, frame);
        assert(WaitUntil([&]() { return link.b_closed; }));
        assert(link.received.empty());
    }
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestOrderAndFragments();
    TestUrgentGoesAhead();
    TestNoPolicyKeepsOrder();
    TestCloseSendsWhatWaited();
    TestBadFragmentsDropTheLink();
    std::cout << "CoopConnectionLanes OK\n";
    return 0;
}
