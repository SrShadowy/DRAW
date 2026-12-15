// F14/P2 — lacunas de robustez encontradas na revisao das alteracoes de monitoramento.
// Cada cenario reproduz o problema ANTES da correcao:
//  versao      : Host sem app_version explicito nao exige versao na UI (applicationVersion() vazio)
//  pong_preauth: Pong antes de autenticar nao e recusado (so Ping era)
//  cliente_pong: o Cliente ecoa Pong antes do handshake (assimetria com o Host)
//  base_seq    : Cliente nao inicializa last_seq_ com o base_seq do snapshot (integracao)
//  docker      : interface virtual com IP 100.64/10 e classificada como Tailscale

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_address.hpp"
#include "net/coop_auth.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 10000;
constexpr char kPassword[] = "tinta";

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

void Pump(int ms) {
    WaitUntil([]() { return false; }, ms);
}

std::shared_ptr<Canvas> Doc() {
    auto doc = std::make_shared<Canvas>(400, 300, 300.0);
    for (int y = 20; y < 60; ++y) {
        for (int x = 20; x < 100; ++x) {
            doc->ActiveLayer()->Grid().SetPixel(x, y, Color32(10, 20, 30, 255));
        }
    }
    return doc;
}

std::unique_ptr<CoopHost> StartHost(std::shared_ptr<Canvas> doc) {
    auto host = std::make_unique<CoopHost>();
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = RoomMode::Free;
    cfg.document = std::move(doc);
    QString error;
    assert(host->Start(cfg, error));
    return host;
}

// Le todos os quadros disponiveis e devolve true se achou um Reject com o motivo esperado.
bool GotReject(QTcpSocket& s, RejectReason expected) {
    FrameDecoder dec;
    bool found = false;
    bool done = WaitUntil([&]() {
        const QByteArray chunk = s.readAll();
        dec.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()), static_cast<size_t>(chunk.size()));
        Frame f;
        while (dec.Next(f) == FrameDecoder::Result::FrameReady) {
            if (f.type == MsgType::Reject) {
                const auto r = DecodeReject(f.payload);
                if (r && r->reason == expected) {
                    found = true;
                    return true;
                }
            }
        }
        return false;
    }, 3000);
    return done && found;
}

} // namespace

static void TestVersionRequiredByDefault() {
    std::cout << "[versao] Host exige versao mesmo sem app_version explicito... ";
    auto host = StartHost(Doc());
    CoopClient client;
    bool ended = false;
    QString reason;
    QObject::connect(&client, &CoopSession::ended, [&](const QString& r) { ended = true; reason = r; });
    ClientConfig cfg;
    cfg.host = "127.0.0.1";
    cfg.port = host->ServerPort();
    cfg.nick = "Antigo";
    cfg.password = kPassword;
    cfg.app_version = "OUTRA-VERSAO";
    client.Connect(cfg);
    assert(WaitUntil([&]() { return ended; }));
    std::cout << reason.toStdString() << std::endl;
    assert(reason == DescribeReject(RejectReason::VersionMismatch));
    host->Leave();
}

static void TestPongBeforeAuthRejected() {
    std::cout << "[pong_preauth] Pong antes de autenticar e recusado como ProtocolError... ";
    auto host = StartHost(Doc());
    QTcpSocket s;
    s.connectToHost("127.0.0.1", host->ServerPort());
    assert(s.waitForConnected(kWaitMs));
    const Bytes frame = EncodeFrame(MsgType::Pong, Encode(PingMsg{7}));
    s.write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
    assert(GotReject(s, RejectReason::ProtocolError));
    std::cout << "recusado" << std::endl;
    host->Leave();
}

static void TestClientDoesNotEchoPongBeforeHandshake() {
    std::cout << "[cliente_pong] Cliente nao ecoa Pong antes do handshake... ";
    QTcpServer fake;
    assert(fake.listen(QHostAddress::LocalHost, 0));
    CoopClient client;
    ClientConfig cfg;
    cfg.host = "127.0.0.1";
    cfg.port = fake.serverPort();
    cfg.nick = "Ana";
    cfg.password = kPassword;
    client.Connect(cfg);
    assert(fake.waitForNewConnection(kWaitMs));
    QTcpSocket* server_side = fake.nextPendingConnection();
    assert(server_side);
    // Servidor falso: ignora o Hello e manda um Ping valido ANTES de qualquer Challenge.
    assert(WaitUntil([&]() { return server_side->bytesAvailable() > 0; }));
    server_side->readAll();
    const Bytes ping = EncodeFrame(MsgType::Ping, Encode(PingMsg{42}));
    server_side->write(reinterpret_cast<const char*>(ping.data()), static_cast<qint64>(ping.size()));
    server_side->flush();
    Pump(300);
    const QByteArray echoed = server_side->readAll();
    FrameDecoder dec;
    dec.Feed(reinterpret_cast<const uint8_t*>(echoed.constData()), static_cast<size_t>(echoed.size()));
    Frame f;
    bool pong = false;
    while (dec.Next(f) == FrameDecoder::Result::FrameReady) {
        pong = pong || f.type == MsgType::Pong;
    }
    std::cout << "bytes ecoados=" << echoed.size() << std::endl;
    assert(!pong && echoed.isEmpty());
    client.Leave();
}

static void TestBaseSeqIntegration() {
    std::cout << "[base_seq] Cliente que entra apos edicoes inicializa last_seq_ com base_seq... ";
    auto doc = Doc();
    auto host = StartHost(doc);
    host->RequestAddLayer("Camada 2", -1);
    host->RequestAddLayer("Camada 3", -1);
    assert(WaitUntil([&]() { return doc->LayerCount() == 3; }));
    CoopClient client;
    bool joined = false;
    QObject::connect(&client, &CoopClient::joined, [&]() { joined = true; });
    ClientConfig cfg;
    cfg.host = "127.0.0.1";
    cfg.port = host->ServerPort();
    cfg.nick = "Ana";
    cfg.password = kPassword;
    client.Connect(cfg);
    assert(WaitUntil([&]() { return joined; }));
    std::cout << "last_seq=" << client.LastAppliedSeq() << " (Host avancou 2 seqs)" << std::endl;
    assert(client.LastAppliedSeq() >= 2);
    // E continua aceitando commits novos depois de entrar.
    host->RequestAddLayer("Camada 4", -1);
    assert(WaitUntil([&]() { return client.Document()->LayerCount() == 4; }));
    host->Leave();
}

static void TestVirtualAdapterWinsOverTailscaleBlock() {
    std::cout << "[docker] docker0 com IP 100.64/10 continua Rede virtual... ";
    const NetworkKind kind = ClassifyNetwork(0x64640102u, "docker0", "docker0");
    std::cout << "kind=" << static_cast<int>(kind) << std::endl;
    assert(kind == NetworkKind::VirtualAdapter);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const std::string only = (argc > 1) ? argv[1] : "";
    if (only.empty() || only == "versao") TestVersionRequiredByDefault();
    if (only.empty() || only == "pong_preauth") TestPongBeforeAuthRejected();
    if (only.empty() || only == "cliente_pong") TestClientDoesNotEchoPongBeforeHandshake();
    if (only.empty() || only == "base_seq") TestBaseSeqIntegration();
    if (only.empty() || only == "docker") TestVirtualAdapterWinsOverTailscaleBlock();
    std::cout << "CoopP2Gaps: todos os testes passaram." << std::endl;
    return 0;
}
