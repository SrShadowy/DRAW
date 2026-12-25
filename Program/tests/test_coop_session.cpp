// F14/C1 — sessao Draw Coop em loopback (Host + clientes no mesmo processo, TCP real em 127.0.0.1).
// Contrato: agents/16_coop_protocol_spec.md §4 (handshake, snapshot, presenca, saida, recusas).

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "io/draw_io.hpp"
#include "coop_raw_crypto.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpSocket>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitTimeoutMs = 5000;
constexpr int kEventSliceMs = 10;
constexpr char kPassword[] = "tinta-fresca";

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitTimeoutMs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(kEventSliceMs);
    }
    return true;
}

// Sockets sao liberados com deleteLater() (pode haver um handler do proprio socket na pilha);
// no app o event loop executa isso, aqui fazemos explicitamente ao fim de cada cenario.
void FlushDeferredDeletes() {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// Processa eventos por um tempo fixo (para provar que algo NAO aconteceu).
void Pump(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        DrawTest::PumpEventsFor(kEventSliceMs);
    }
}

Canvas BuildDocument() {
    Canvas canvas(640, 480, 300.0);
    Layer* base = canvas.ActiveLayer();
    for (int y = 50; y < 300; ++y) {
        for (int x = 40; x < 600; ++x) {
            base->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y), 120, 255));
        }
    }
    canvas.AddLayer("Linhas", LayerType::Raster);
    return canvas;
}

struct ClientProbe {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    bool ended = false;
    QString end_reason;
    Bytes snapshot;
    std::vector<CursorMsg> cursors;
    std::vector<uint16_t> left;

    ClientProbe() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::ended, [this](const QString& r) {
            ended = true;
            end_reason = r;
        });
        QObject::connect(client.get(), &CoopClient::snapshotReceived,
                         [this](const std::vector<uint8_t>& b) { snapshot = b; });
        QObject::connect(client.get(), &CoopSession::remoteCursor,
                         [this](const CursorMsg& c) { cursors.push_back(c); });
        QObject::connect(client.get(), &CoopSession::remotePeerLeft,
                         [this](quint16 id) { left.push_back(id); });
    }

    void Join(uint16_t port, const std::string& nick, const std::string& password = kPassword) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = password;
        cfg.app_version = "test";
        client->Connect(cfg);
    }
};

HostConfig MakeHostConfig(const Canvas& doc, size_t max_peers = kMaxPeers) {
    HostConfig cfg;
    cfg.app_version = "test";   // bate com ClientProbe/Join deste arquivo
    cfg.room_name = "Sala de Teste";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.max_peers = max_peers;
    cfg.snapshot_provider = [&doc]() {
        Bytes bytes;
        assert(IsOk(DrawIO::SaveToBuffer(doc, bytes)));
        return bytes;
    };
    return cfg;
}

} // namespace

static void TestJoinSnapshotAndPresence() {
    std::cout << "[Teste 1] Dois amigos entram: documento identico, lista e cursores..." << std::endl;
    const Canvas doc = BuildDocument();
    Bytes doc_bytes;
    assert(IsOk(DrawIO::SaveToBuffer(doc, doc_bytes)));

    CoopHost host;
    QString error;
    assert(host.Start(MakeHostConfig(doc), error));
    std::vector<CursorMsg> host_cursors;
    QObject::connect(&host, &CoopSession::remoteCursor,
                     [&host_cursors](const CursorMsg& c) { host_cursors.push_back(c); });

    ClientProbe ana;
    ClientProbe bia;
    ana.Join(host.ServerPort(), "Ana");
    assert(WaitUntil([&]() { return ana.joined; }));
    bia.Join(host.ServerPort(), "Bia");
    assert(WaitUntil([&]() { return bia.joined; }));

    // Documento recebido = documento do Host, byte a byte; e carrega no mesmo canvas.
    assert(ana.snapshot == doc_bytes && bia.snapshot == doc_bytes);
    Canvas loaded(1, 1);
    assert(IsOk(DrawIO::LoadFromBuffer(ana.snapshot.data(), ana.snapshot.size(), loaded)));
    Bytes reloaded;
    assert(IsOk(DrawIO::SaveToBuffer(loaded, reloaded)));
    assert(reloaded == doc_bytes);
    std::cout << "  documento de " << doc_bytes.size() << " bytes identico nos dois clientes" << std::endl;

    // Todos enxergam os 3 participantes, com ids distintos.
    assert(WaitUntil([&]() { return host.Peers().size() == 3 && ana.client->Peers().size() == 3 &&
                                    bia.client->Peers().size() == 3; }));
    assert(ana.client->LocalPeerId() != bia.client->LocalPeerId());
    assert(ana.client->RoomName() == "Sala de Teste");

    // Cursor da Ana chega na Bia e no Host com o id REAL da Ana (o id declarado e ignorado).
    CursorMsg spoofed;
    spoofed.peer_id = 999;
    spoofed.x = 321.5;
    spoofed.y = 77.25;
    spoofed.tool = 3;
    spoofed.layer_id = 1;
    ana.client->SendLocalCursor(spoofed);
    assert(WaitUntil([&]() { return !bia.cursors.empty() && !host_cursors.empty(); }));
    assert(bia.cursors.back().peer_id == ana.client->LocalPeerId());
    assert(host_cursors.back().peer_id == ana.client->LocalPeerId());
    assert(bia.cursors.back().x == 321.5 && bia.cursors.back().y == 77.25);
    assert(ana.cursors.empty());   // o proprio cursor nao volta

    // Cursor do Host chega nos dois com id 0.
    host.SendLocalCursor(spoofed);
    assert(WaitUntil([&]() { return !ana.cursors.empty() && bia.cursors.size() == 2; }));
    assert(ana.cursors.back().peer_id == CoopHost::kHostPeerId);

    // Ana sai: Bia e Host sao avisados, a lista encolhe.
    const uint16_t ana_id = ana.client->LocalPeerId();
    ana.client->Leave();
    assert(ana.ended);
    assert(WaitUntil([&]() { return !bia.left.empty() && host.Peers().size() == 2; }));
    assert(bia.left.back() == ana_id);
    assert(WaitUntil([&]() { return bia.client->Peers().size() == 2; }));

    // Host encerra: Bia recebe o motivo.
    host.Leave();
    assert(WaitUntil([&]() { return bia.ended; }));
    std::cout << "  Bia: \"" << bia.end_reason.toStdString() << "\"" << std::endl;
    assert(bia.end_reason == DescribeReject(RejectReason::HostClosed));
}

static void TestRejections() {
    std::cout << "[Teste 2] Senha errada, apelido repetido e sala cheia sao recusados..." << std::endl;
    const Canvas doc = BuildDocument();
    CoopHost host;
    QString error;
    assert(host.Start(MakeHostConfig(doc, /*max_peers=*/2), error));

    ClientProbe intruder;
    intruder.Join(host.ServerPort(), "Intruso", "senha-errada");
    assert(WaitUntil([&]() { return intruder.ended; }));
    assert(!intruder.joined && intruder.snapshot.empty());
    assert(intruder.end_reason == DescribeReject(RejectReason::WrongPassword));

    ClientProbe clone;
    clone.Join(host.ServerPort(), "Anfitriao");
    assert(WaitUntil([&]() { return clone.ended; }));
    assert(clone.end_reason == DescribeReject(RejectReason::BadNickname));

    ClientProbe first;
    first.Join(host.ServerPort(), "Primeiro");
    assert(WaitUntil([&]() { return first.joined; }));
    ClientProbe late;
    late.Join(host.ServerPort(), "Atrasado");
    assert(WaitUntil([&]() { return late.ended; }));
    assert(late.end_reason == DescribeReject(RejectReason::RoomFull));

    assert(host.Peers().size() == 2);   // Host + Primeiro; ninguem mais entrou
    host.Leave();
}

static void TestGarbageClientIsDropped() {
    std::cout << "[Teste 3] Conexao que envia lixo e derrubada sem afetar a sala..." << std::endl;
    const Canvas doc = BuildDocument();
    CoopHost host;
    QString error;
    assert(host.Start(MakeHostConfig(doc), error));
    ClientProbe ana;
    ana.Join(host.ServerPort(), "Ana");
    assert(WaitUntil([&]() { return ana.joined; }));

    QTcpSocket raw;
    raw.connectToHost("127.0.0.1", host.ServerPort());
    assert(raw.waitForConnected(kWaitTimeoutMs));
    raw.write("GET / HTTP/1.1\r\nHost: draw\r\n\r\n");
    assert(WaitUntil([&]() { return raw.state() == QAbstractSocket::UnconnectedState; }));

    // Mensagem valida fora de ordem (AUTH antes de HELLO) tambem derruba.
    QTcpSocket rude;
    rude.connectToHost("127.0.0.1", host.ServerPort());
    assert(rude.waitForConnected(kWaitTimeoutMs));
    const Bytes early_auth = EncodeFrame(MsgType::Auth, Encode(AuthMsg{}));
    rude.write(reinterpret_cast<const char*>(early_auth.data()), static_cast<qint64>(early_auth.size()));
    assert(WaitUntil([&]() { return rude.state() == QAbstractSocket::UnconnectedState; }));

    Pump(100);
    assert(!ana.ended && host.Peers().size() == 2);
    host.Leave();
}

static void TestStartGuards() {
    std::cout << "[Teste 4] Sala na rede exige senha; apelido invalido recusado..." << std::endl;
    const Canvas doc = BuildDocument();
    QString error;

    HostConfig open_to_lan = MakeHostConfig(doc);
    open_to_lan.bind_address = QHostAddress::Any;
    open_to_lan.password.clear();
    CoopHost a;
    assert(!a.Start(open_to_lan, error) && !error.isEmpty());

    HostConfig loopback_no_password = MakeHostConfig(doc);
    loopback_no_password.password.clear();
    CoopHost b;
    assert(b.Start(loopback_no_password, error));   // so a propria maquina: senha opcional
    b.Leave();

    HostConfig bad_nick = MakeHostConfig(doc);
    bad_nick.nick = "";
    CoopHost c;
    assert(!c.Start(bad_nick, error));
}

static void TestNetworkNoticesProgressSlowAndDrop() {
    std::cout << "[Teste 5] Notificacoes de rede: progresso %, lentidao e queda inesperada..." << std::endl;
    const Canvas doc = BuildDocument();
    CoopHost host;
    HostConfig hcfg = MakeHostConfig(doc);
    hcfg.timeouts.ping_interval_ms = 30;
    hcfg.timeouts.slow_rtt_ms = 0;   // qualquer RTT >= 0 dispara aviso de lentidao no Pong
    QString error;
    assert(host.Start(hcfg, error));

    struct NoticeLog {
        std::vector<std::tuple<NetworkNoticeKind, QString, int>> items;
        int last_rtt = -1;
        void Attach(CoopSession& s) {
            QObject::connect(&s, &CoopSession::networkNotice,
                             [this](NetworkNoticeKind k, const QString& t, int p) {
                                 items.emplace_back(k, t, p);
                             });
            QObject::connect(&s, &CoopSession::networkLatencyUpdated,
                             [this](int rtt, int) { last_rtt = rtt; });
        }
        bool Has(NetworkNoticeKind kind, int min_percent = -1) const {
            return std::any_of(items.begin(), items.end(), [kind, min_percent](const auto& e) {
                return std::get<0>(e) == kind && std::get<2>(e) >= min_percent;
            });
        }
    };

    NoticeLog host_log;
    host_log.Attach(host);

    ClientProbe ana;
    NoticeLog client_log;
    client_log.Attach(*ana.client);

    ClientConfig ccfg;
    ccfg.host = "127.0.0.1";
    ccfg.port = host.ServerPort();
    ccfg.nick = "Ana";
    ccfg.password = kPassword;
    ccfg.app_version = "test";
    ccfg.timeouts.ping_interval_ms = 30;
    ccfg.timeouts.slow_rtt_ms = 0;
    ana.client->Connect(ccfg);

    assert(WaitUntil([&]() { return ana.joined; }));
    assert(client_log.Has(NetworkNoticeKind::Loading));
    assert(client_log.Has(NetworkNoticeKind::Progress, 100));
    assert(client_log.Has(NetworkNoticeKind::Ok));
    assert(host_log.Has(NetworkNoticeKind::Progress, 100));
    assert(host_log.Has(NetworkNoticeKind::Ok));

    // Aguarda pelo menos um ciclo Ping/Pong para disparar aviso de lentidao (Slow) e RTT medido.
    assert(WaitUntil([&]() {
        return client_log.Has(NetworkNoticeKind::Slow) && host_log.Has(NetworkNoticeKind::Slow) &&
               client_log.last_rtt >= 0 && host_log.last_rtt >= 0;
    }));

    // Encerrar a sala sem Bye do cliente dispara Disconnected no cliente.
    host.Leave();
    assert(WaitUntil([&]() { return ana.ended; }));
    assert(client_log.Has(NetworkNoticeKind::Disconnected));
}

static void TestP2HandshakeVersionAndBaseSeq() {
    std::cout << "[Teste 6] P2: Ping pre-auth, VersionMismatch e base_seq no snapshot..." << std::endl;
    auto doc = std::make_shared<Canvas>(640, 480, 300.0);
    HostConfig hcfg = MakeHostConfig(*doc);
    hcfg.document = doc;
    hcfg.snapshot_provider = nullptr;
    hcfg.app_version = "2.0";

    CoopHost host;
    QString error;
    assert(host.Start(hcfg, error));

    // Ping antes de autenticar: recusado imediatamente com ProtocolError (nao espera timeout).
    QTcpSocket pinger;
    pinger.connectToHost("127.0.0.1", host.ServerPort());
    assert(pinger.waitForConnected(kWaitTimeoutMs));
    const Bytes ping_frame = EncodeFrame(MsgType::Ping, Encode(PingMsg{7}));
    pinger.write(reinterpret_cast<const char*>(ping_frame.data()), static_cast<qint64>(ping_frame.size()));
    assert(WaitUntil([&]() { return pinger.state() == QAbstractSocket::UnconnectedState; }));
    FrameDecoder pinger_dec;
    const QByteArray pinger_bytes = pinger.readAll();
    pinger_dec.Feed(reinterpret_cast<const uint8_t*>(pinger_bytes.constData()),
                    static_cast<size_t>(pinger_bytes.size()));
    Frame pinger_frame;
    assert(pinger_dec.Next(pinger_frame) == FrameDecoder::Result::FrameReady);
    assert(pinger_frame.type == MsgType::Reject);
    assert(DecodeReject(pinger_frame.payload)->reason == RejectReason::ProtocolError);

    // Versao diferente da exigida pelo Host -> VersionMismatch.
    ClientProbe old_client;
    ClientConfig old_cfg;
    old_cfg.host = "127.0.0.1";
    old_cfg.port = host.ServerPort();
    old_cfg.nick = "Antigo";
    old_cfg.password = kPassword;
    old_cfg.app_version = "1.0";
    old_client.client->Connect(old_cfg);
    assert(WaitUntil([&]() { return old_client.ended; }));
    assert(old_client.end_reason == DescribeReject(RejectReason::VersionMismatch));

    // Avanca a sequencia da sala antes de um convidado entrar: base_seq vem > 0.
    host.RequestAddLayer("Camada 2", -1);
    host.RequestAddLayer("Camada 3", -1);

    QTcpSocket raw;
    raw.connectToHost("127.0.0.1", host.ServerPort());
    assert(raw.waitForConnected(kWaitTimeoutMs));
    DrawTest::RawCrypto crypto(kPassword);
    const Bytes hello = EncodeFrame(MsgType::Hello, crypto.Hello("2.0"));
    raw.write(reinterpret_cast<const char*>(hello.data()), static_cast<qint64>(hello.size()));
    FrameDecoder dec;
    std::optional<uint64_t> seen_base_seq;
    assert(WaitUntil([&]() {
        const QByteArray chunk = raw.readAll();
        dec.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()), static_cast<size_t>(chunk.size()));
        Frame f;
        while (dec.Next(f) == FrameDecoder::Result::FrameReady) {
            crypto.Unpack(f);
            if (f.type == MsgType::Challenge) {
                const Bytes auth = EncodeFrame(MsgType::Auth, crypto.Auth(f));
                raw.write(reinterpret_cast<const char*>(auth.data()), static_cast<qint64>(auth.size()));
                crypto.Secure();
                const Bytes join = crypto.Pack(EncodeFrame(MsgType::Join, Encode(JoinMsg{"Cru"})));
                raw.write(reinterpret_cast<const char*>(join.data()), static_cast<qint64>(join.size()));
            } else if (f.type == MsgType::SnapshotBegin) {
                const auto sb = DecodeSnapshotBegin(f.payload);
                assert(sb);
                seen_base_seq = sb->base_seq;
            }
        }
        return seen_base_seq.has_value();
    }));
    assert(*seen_base_seq >= 2);
    raw.disconnectFromHost();

    // CoopReplica inicializada com base_seq recusa commit antigo (<= base_seq) e aceita > base_seq.
    CoopReplica replica(*doc, 1, *seen_base_seq);
    std::optional<AppliedCommit> applied;
    CommitMsg stale;
    stale.seq = *seen_base_seq;
    assert(!replica.BeginCommit(stale, applied));
    CommitMsg fresh;
    fresh.seq = *seen_base_seq + 1;
    fresh.layer_id = doc->GetLayer(0)->Id();
    assert(replica.BeginCommit(fresh, applied) && applied.has_value());

    host.Leave();
}

static void TestCursorRateLimit() {
    std::cout << "[Teste 7] C1: rate-limit de cursor no Host..." << std::endl;
    const Canvas doc = BuildDocument();
    CoopHost host;
    QString error;
    assert(host.Start(MakeHostConfig(doc), error));

    std::vector<CursorMsg> host_cursors;
    QObject::connect(&host, &CoopSession::remoteCursor,
                     [&host_cursors](const CursorMsg& c) { host_cursors.push_back(c); });

    ClientProbe ana;
    ClientProbe bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    assert(WaitUntil([&]() { return ana.joined && bia.joined; }));
    // `joined` sai no cliente ao ENVIAR o Ready; o Host so repassa cursor a quem ele ja marcou como
    // pronto. Sem esperar a lista do Host, a rajada da Ana podia chegar antes do Ready da Bia.
    constexpr size_t kRoomSize = 3;   // Host + Ana + Bia
    assert(WaitUntil([&]() { return host.Peers().size() == kRoomSize; }));

    // Rajada de 30 cursores em menos de 1 ms: o Host limita (~16 ms por peer).
    constexpr int kBurstCount = 30;
    for (int i = 0; i < kBurstCount; ++i) {
        CursorMsg c;
        c.x = 10.0 + i;
        c.y = 20.0 + i;
        c.visible = true;
        ana.client->SendLocalCursor(c);
    }
    // Esconder o cursor (visible=false apos visible=true) passa na hora mesmo dentro da janela.
    // O TCP entrega em ordem: quando ele chega na Bia, a rajada inteira ja passou pelo limite do
    // Host. Serve de marco do fim da rajada, sem depender de um tempo fixo de espera.
    CursorMsg hide;
    hide.visible = false;
    ana.client->SendLocalCursor(hide);
    assert(WaitUntil([&]() { return !bia.cursors.empty() && !bia.cursors.back().visible; }));

    constexpr size_t kBurstRelayCeiling = 5;
    const size_t relayed_from_burst = bia.cursors.size() - 1;
    std::cout << "  rajada de " << kBurstCount << " cursores -> repassados=" << relayed_from_burst
              << std::endl;
    assert(relayed_from_burst >= 1 && relayed_from_burst < kBurstRelayCeiling);
    assert(host_cursors.size() == bia.cursors.size());

    // Apos passar a janela kMinCursorRelayMs, o proximo cursor volta a ser repassado.
    Pump(kMinCursorRelayMs + 10);
    const size_t before_next = bia.cursors.size();
    CursorMsg after;
    after.x = 99.0;
    after.y = 88.0;
    after.visible = true;
    ana.client->SendLocalCursor(after);
    assert(WaitUntil([&]() { return bia.cursors.size() == before_next + 1; }));
    assert(bia.cursors.back().x == 99.0 && bia.cursors.back().y == 88.0);
    host.Leave();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestJoinSnapshotAndPresence();
    FlushDeferredDeletes();
    TestRejections();
    FlushDeferredDeletes();
    TestGarbageClientIsDropped();
    FlushDeferredDeletes();
    TestStartGuards();
    FlushDeferredDeletes();
    TestNetworkNoticesProgressSlowAndDrop();
    FlushDeferredDeletes();
    TestP2HandshakeVersionAndBaseSeq();
    FlushDeferredDeletes();
    TestCursorRateLimit();
    FlushDeferredDeletes();
    std::cout << "CoopSession: todos os testes passaram." << std::endl;
    return 0;
}
