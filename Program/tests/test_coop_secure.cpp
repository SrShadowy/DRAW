// Draw Coop, protocolo 15 — senha provada pelos dois lados e conexão cifrada:
//  - o CPace dá os valores oficiais do padrão (draft-irtf-cfrg-cpace, B.1), inclusive a recusa dos
//    pontos que dariam uma chave conhecida;
//  - quadro alterado, repetido, trocado de ordem ou devolvido a quem o mandou não abre;
//  - numa sala de verdade, quem escuta a rede não vê apelido, nome da sala nem documento;
//  - um byte trocado no caminho derruba a conexão, e o convidado volta sem estragar o desenho;
//  - um anfitrião que não sabe a senha é recusado antes de mandar qualquer coisa.

#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_auth.hpp"
#include "net/coop_client.hpp"
#include "net/coop_connection.hpp"
#include "net/coop_host.hpp"
#include "net/coop_secure_channel.hpp"
#include "net/coop_tcp_transport.hpp"

#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 15000;
constexpr char kPassword[] = "tinta fresca";
constexpr char kNick[] = "Anacleta";
constexpr char kRoomName[] = "Sala do Pincel";
constexpr int kFlipWaitMs = 300;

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

template <size_t N>
std::array<uint8_t, N> Hex(const char* text) {
    const QByteArray raw = QByteArray::fromHex(text);
    assert(raw.size() == static_cast<qsizetype>(N));
    std::array<uint8_t, N> out{};
    std::copy(raw.begin(), raw.end(), out.begin());
    return out;
}

void TestOfficialVectors() {
    std::cout << "[cpace] valores oficiais..." << std::endl;
    const QByteArray sid = QByteArray::fromHex("7e4b4791d6a8ef019b936c79fb7f2c57");
    const std::string_view session(sid.constData(), static_cast<size_t>(sid.size()));
    const auto generator = Pake::Generator("Password", "\x0b" "A_initiator" "\x0b" "B_responder", session);
    assert(generator == Hex<32>("d04bf6d41f6a289632a2e929fa29bebd51092512a7829fdde7d314b62f05a73f"));

    const auto ya = Hex<32>("21b4f4bd9e64ed355c3eb676a28ebedaf6d8f17bdc365995b319097153044080");
    const auto yb = Hex<32>("848b0779ff415f0af4ea14df9dd1d3c29ac41d836c7808896c4eba19c51ac40a");
    const auto share_a = Pake::ScalarMult(ya, generator);
    const auto share_b = Pake::ScalarMult(yb, generator);
    assert(share_a && *share_a == Hex<32>("1d13c89278cdadd826f6d8d7f887701430f8380ddc17611cdd6dc989ce0c9f32"));
    assert(share_b && *share_b == Hex<32>("248cccf6d5cdc3646f0ad593f9e6cef4e69d4945f8372e623512ecea32185623"));

    const auto secret = Pake::ScalarMult(ya, *share_b);
    assert(secret && secret == Pake::ScalarMult(yb, *share_a));
    assert(*secret == Hex<32>("5b067effbdc0b2a0e1d907b21ebb25cfedb96a852179a847c37e43ee71322c6b"));
    assert(Pake::DeriveSharedKey(session, *secret, *share_a, "ADa", *share_b, "ADb") ==
           Hex<64>("6e19b875f7a561d6b3ca3dbb9ef42ac55de3e717881018204b8922b4d5e53bb2"
                   "aa82c300bea7b65d2b671da71922ddf6472301b79bc270adfa8bf413285f2263"));

    const auto scalar = Hex<32>("af46e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449aff");
    for (const char* low_order : {"0000000000000000000000000000000000000000000000000000000000000000",
                                  "0100000000000000000000000000000000000000000000000000000000000000",
                                  "ecffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f",
                                  "e0eb7a7c3b41b8ae1656e3faf19fc46ada098deb9c32b1fd866205165f49b800",
                                  "5f9c95bca3508c24b1d0b1559c83ef5b04445cc4581c8e86d8224eddd09f1157",
                                  "edffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f",
                                  "eeffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f"}) {
        assert(!Pake::ScalarMult(scalar, Hex<32>(low_order)));
        assert(!PakeExchange(PakeRole::Host, kPassword, Nonce{}).Finish(Hex<32>(low_order)));
    }
    const char* const with_top_bit[][2] = {
        {"daffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
         "d8e2c776bbacd510d09fd9278b7edcd25fc5ae9adfba3b6e040e8d3b71b21806"},
        {"dbffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
         "c85c655ebe8be44ba9c0ffde69f2fe10194458d137f09bbff725ce58803cdb38"},
        {"d9ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
         "db64dafa9b8fdd136914e61461935fe92aa372cb056314e1231bc4ec12417456"},
        {"cdeb7a7c3b41b8ae1656e3faf19fc46ada098deb9c32b1fd866205165f49b880",
         "e062dcd5376d58297be2618c7498f55baa07d7e03184e8aada20bca28888bf7a"},
        {"4c9c95bca3508c24b1d0b1559c83ef5b04445cc4581c8e86d8224eddd09f11d7",
         "993c6ad11c4c29da9a56f7691fd0ff8d732e49de6250b6c2e80003ff4629a175"}};
    for (const auto& [point, expected] : with_top_bit) {
        assert(Pake::ScalarMult(scalar, Hex<32>(point)) == Hex<32>(expected));
    }
}

Frame AsFrame(const Bytes& bytes) {
    FrameDecoder decoder;
    decoder.Feed(bytes.data(), bytes.size());
    Frame frame;
    const auto result = decoder.Next(frame);
    assert(result == FrameDecoder::Result::FrameReady);
    return frame;
}

void TestChannelRefusesTampering() {
    std::cout << "[canal] alterado, repetido, fora de ordem e devolvido não abrem..." << std::endl;
    SecretBytes k1;
    SecretBytes k2;
    k1.fill(1);
    k2.fill(2);
    const Bytes payload = {10, 20, 30};
    const auto seal_two = [&](SecureChannel& from) {
        const Frame first = AsFrame(from.Seal(EncodeFrame(MsgType::Cursor, payload)));
        const Frame second = AsFrame(from.Seal(EncodeFrame(MsgType::Ready, {})));
        return std::pair(first, second);
    };
    {
        SecureChannel guest(k1, k2);
        SecureChannel host(k2, k1);
        const auto [first, second] = seal_two(guest);
        assert(first.type == MsgType::Sealed && second.type == MsgType::Sealed);
        const auto a = host.Open(first);
        const auto b = host.Open(second);
        assert(a && a->type == MsgType::Cursor && a->payload == payload);
        assert(b && b->type == MsgType::Ready && b->payload.empty());
        assert(!host.Open(second));                      // repetido
    }
    for (size_t at = 0; at < 2 + payload.size() + 16; ++at) {   // tipo, conteúdo e selo
        SecureChannel guest(k1, k2);
        SecureChannel host(k2, k1);
        Frame first = seal_two(guest).first;
        first.payload[at] ^= 1;
        assert(!host.Open(first));
    }
    SecureChannel guest(k1, k2);
    SecureChannel host(k2, k1);
    const auto [first, second] = seal_two(guest);
    assert(!host.Open(second));                          // faltou o primeiro
    assert(!guest.Open(first));                          // devolvido a quem mandou
    assert(!host.Open(Frame{MsgType::Sealed, Bytes(5)}));
    assert(!host.Open(Frame{MsgType::Cursor, payload})); // em claro
}

// Alguém no meio do caminho: repassa os dois sentidos, guarda tudo e troca um byte quando mandam.
class Wiretap {
public:
    explicit Wiretap(uint16_t host_port) {
        const bool listening = server_.listen(QHostAddress::LocalHost);
        assert(listening);
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this, host_port]() {
            QTcpSocket* guest = server_.nextPendingConnection();
            auto* host = new QTcpSocket(guest);
            host->connectToHost(QHostAddress::LocalHost, host_port);
            Relay(guest, host, false);
            Relay(host, guest, true);
            ++connections;
        });
    }
    [[nodiscard]] uint16_t Port() const { return server_.serverPort(); }
    [[nodiscard]] bool Saw(const std::string& text) const {
        return seen_.contains(QByteArrayView(text.data(), static_cast<qsizetype>(text.size())));
    }
    [[nodiscard]] qsizetype Bytes() const { return seen_.size(); }

    int connections = 0;
    bool flip_next_from_host = false;

private:
    void Relay(QTcpSocket* from, QTcpSocket* to, bool from_host) {
        QObject::connect(from, &QTcpSocket::readyRead, to, [this, from, to, from_host]() {
            QByteArray data = from->readAll();
            seen_ += data;
            if (from_host && flip_next_from_host) {
                flip_next_from_host = false;
                data[data.size() - 1] = static_cast<char>(data.back() ^ 1);
            }
            to->write(data);
        });
        QObject::connect(from, &QTcpSocket::disconnected, to, [to]() { to->disconnectFromHost(); });
    }
    QTcpServer server_;
    QByteArray seen_;
};

std::shared_ptr<Canvas> SmallDocument() {
    auto doc = std::make_shared<Canvas>(300, 200, 300.0);
    for (int x = 10; x < 200; ++x) {
        doc->ActiveLayer()->Grid().SetPixel(x, 50, Color32(200, 30, 90, 255));
    }
    return doc;
}

void StartRoom(CoopHost& host, const std::shared_ptr<Canvas>& doc) {
    HostConfig cfg;
    cfg.room_name = kRoomName;
    cfg.nick = "Dono";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = RoomMode::Free;
    cfg.document = doc;
    QString error;
    const bool started = host.Start(cfg, error);
    assert(started);
}

ClientConfig GuestConfig(uint16_t port, const std::string& password = kPassword) {
    ClientConfig cfg;
    cfg.host = QStringLiteral("127.0.0.1");
    cfg.port = port;
    cfg.nick = kNick;
    cfg.password = password;
    cfg.timeouts.reconnect_base_ms = 20;
    return cfg;
}

void TestEavesdropperAndFlippedByte() {
    std::cout << "[rede] quem escuta não lê nada; byte trocado derruba e o convidado volta..." << std::endl;
    const auto doc = SmallDocument();
    CoopHost host;
    StartRoom(host, doc);
    Wiretap wire(host.ServerPort());
    CoopClient guest;
    bool joined = false;
    bool ended = false;
    QObject::connect(&guest, &CoopClient::joined, &guest, [&joined]() { joined = true; });
    QObject::connect(&guest, &CoopSession::ended, &guest, [&ended](const QString&) { ended = true; });
    guest.Connect(GuestConfig(wire.Port()));
    assert(WaitUntil([&joined]() { return joined; }));
    assert(guest.RoomName() == kRoomName);
    host.RequestAddLayer("Camada Secreta", -1);
    assert(WaitUntil([&]() { return guest.Document()->LayerCount() == 2; }));
    std::cout << "  " << wire.Bytes() << " bytes escutados" << std::endl;
    assert(wire.Saw(kCoopAppVersion));   // a escuta funciona: o Hello vai em claro
    for (const std::string& secret : {std::string(kNick), std::string(kRoomName), std::string(kPassword),
                                      std::string("Dono"), std::string("Camada Secreta")}) {
        assert(!wire.Saw(secret));
    }

    const int before = wire.connections;
    wire.flip_next_from_host = true;
    host.RequestAddLayer("Terceira", -1);
    assert(WaitUntil([&]() { return wire.connections > before && guest.Document()->LayerCount() == 3; }));
    assert(!ended);
    assert(TestHash::HashCanvasPixels(*guest.Document()) == TestHash::HashCanvasPixels(*doc));
    guest.Leave();
    host.Leave();
}

// Fala o protocolo, mas inventa a senha: é o que um endereço falso consegue fazer.
class Impostor {
public:
    explicit Impostor(bool welcome_in_clear) {
        const bool listening = server_.listen(QHostAddress::LocalHost);
        assert(listening);
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this, welcome_in_clear]() {
            conn_ = std::make_unique<CoopConnection>(new TcpTransport(server_.nextPendingConnection()),
                [this, welcome_in_clear](const Frame& frame) {
                    if (frame.type == MsgType::Hello) {
                        const auto hello = DecodeHello(frame.payload);
                        const PakeExchange pake(PakeRole::Host, "chute", hello->client_nonce);
                        keys_ = pake.Finish(hello->share);
                        conn_->Send(MsgType::Challenge, Encode(ChallengeMsg{pake.Share()}));
                    } else if (frame.type == MsgType::Auth) {
                        proof_matched = ProofEquals(DecodeAuth(frame.payload)->proof, keys_->guest_proof);
                        WelcomeMsg welcome;
                        welcome.peer_id = 2;
                        if (welcome_in_clear) {
                            conn_->Send(MsgType::Welcome, Encode(welcome));
                            return;
                        }
                        SecureChannel wrong(keys_->host_to_guest, keys_->guest_to_host);
                        conn_->Send(MsgType::Sealed,
                                    AsFrame(wrong.Seal(EncodeFrame(MsgType::Welcome, Encode(welcome)))).payload);
                    }
                }, []() {});
        });
    }
    [[nodiscard]] uint16_t Port() const { return server_.serverPort(); }
    bool proof_matched = false;

private:
    QTcpServer server_;
    std::unique_ptr<CoopConnection> conn_;
    std::optional<SessionKeys> keys_;
};

void TestImpostorIsRefused() {
    std::cout << "[impostor] anfitrião que não sabe a senha é recusado..." << std::endl;
    for (const bool in_clear : {false, true}) {
        Impostor impostor(in_clear);
        CoopClient guest;
        bool joined = false;
        QString reason;
        QObject::connect(&guest, &CoopClient::joined, &guest, [&joined]() { joined = true; });
        QObject::connect(&guest, &CoopSession::ended, &guest, [&reason](const QString& why) { reason = why; });
        guest.Connect(GuestConfig(impostor.Port()));
        assert(WaitUntil([&reason]() { return !reason.isEmpty(); }));
        assert(reason.contains(QStringLiteral("não provou que conhece a senha")));
        assert(!joined && !guest.Document() && !impostor.proof_matched);
    }
}

void TestWrongPasswordIsRefused() {
    std::cout << "[senha] convidado com a senha errada é avisado..." << std::endl;
    CoopHost host;
    StartRoom(host, SmallDocument());
    CoopClient guest;
    QString reason;
    QObject::connect(&guest, &CoopSession::ended, &guest, [&reason](const QString& why) { reason = why; });
    guest.Connect(GuestConfig(host.ServerPort(), "tinta seca"));
    assert(WaitUntil([&reason]() { return !reason.isEmpty(); }));
    assert(reason == DescribeReject(RejectReason::WrongPassword));
    host.Leave();
}

void ReportSpeed() {
    constexpr size_t kChunk = 16 * 1024;
    constexpr int kRounds = 4000;
    SecretBytes key{};
    SecureChannel a(key, key);
    SecureChannel b(key, key);
    const Bytes frame = EncodeFrame(MsgType::SnapshotChunk, Bytes(kChunk, 7));
    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < kRounds; ++i) {
        const bool opened = b.Open(AsFrame(a.Seal(frame))).has_value();
        assert(opened);
    }
    const double mib = static_cast<double>(kChunk) * kRounds / (1024.0 * 1024.0);
    std::cout << "[medida] fechar e abrir: " << mib * 1000.0 / static_cast<double>(std::max<qint64>(1, clock.elapsed()))
              << " MiB/s" << std::endl;
    clock.restart();
    constexpr int kExchanges = 100;
    for (int i = 0; i < kExchanges; ++i) {
        const PakeExchange guest(PakeRole::Guest, kPassword, Nonce{});
        const PakeExchange host(PakeRole::Host, kPassword, Nonce{});
        const bool ok = guest.Finish(host.Share()) && host.Finish(guest.Share());
        assert(ok);
    }
    std::cout << "[medida] entrada na sala, os dois lados: "
              << static_cast<double>(clock.elapsed()) / kExchanges << " ms" << std::endl;
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestOfficialVectors();
    TestChannelRefusesTampering();
    TestEavesdropperAndFlippedByte();
    TestImpostorIsRefused();
    TestWrongPasswordIsRefused();
    ReportSpeed();
    std::cout << "[PASS] sala com senha provada e conexao cifrada" << std::endl;
    return 0;
}
