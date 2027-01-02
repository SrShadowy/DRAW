// Salas online (F66): anfitrião e convidado se encontram pelo servidor de salas, com o protocolo do
// coop passando por dentro sem mudança.
//
// Com DRAW_ROOM_SERVER no ambiente, a sessão completa roda contra aquele servidor em vez do de mentira.

#undef NDEBUG
#include <cassert>

#include "canvas_pixel_hash.hpp"
#include "coop/fake_room_server.hpp"
#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "net/coop_room_transport.hpp"
#include "net/coop_room_directory.hpp"
#include "net/coop_room_server.hpp"
#include "net/coop_web_socket.hpp"

#include <QCoreApplication>
#include <iostream>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 20000;
constexpr int kSheet = 256;

template <typename Condition>
bool WaitUntil(Condition&& condition) {
    return DrawTest::WaitFor(std::forward<Condition>(condition), kWaitMs);
}

HostConfig OnlineConfig(const QUrl& server, const std::shared_ptr<Canvas>& doc, const std::string& password) {
    HostConfig config;
    config.nick = "Ana";
    config.room_name = "Desenho livre";
    config.password = password;
    config.room_server = server;
    config.document = doc;
    config.max_peers = 4;
    return config;
}

ClientConfig GuestConfig(const QUrl& server, const QString& room, const std::string& password) {
    ClientConfig config;
    config.nick = "Leo";
    config.password = password;
    config.room_server = server;
    config.room_id = room;
    return config;
}

struct Guest {
    CoopClient client;
    bool joined = false;
    QString ended;

    Guest() {
        QObject::connect(&client, &CoopClient::joined, &client, [this]() { joined = true; });
        QObject::connect(&client, &CoopSession::ended, &client, [this](const QString& reason) { ended = reason; });
    }
};

std::shared_ptr<Canvas> PaintedSheet() {
    auto doc = std::make_shared<Canvas>(kSheet, kSheet);
    for (int i = 0; i < kSheet; ++i) {
        doc->ActiveLayer()->Grid().SetPixel(i, i, Color32(200, 30, 90, 255));
    }
    return doc;
}

void TestInvite() {
    std::cout << "[convite] aceita traço, espaço e minúsculas; endereço de rede não é convite\n";
    assert(ParseRoomId(" kxpt-7m2q ") == QStringLiteral("KXPT7M2Q"));
    assert(ParseInvite("KXPT 7M2Q")->room_id == QStringLiteral("KXPT7M2Q"));
    assert(ParseInvite("KXPT 7M2Q")->server == RoomServerUrl());
    assert(FormatInvite("KXPT7M2Q", RoomServerUrl()) == "KXPT-7M2Q");
    // Outro servidor: vai no convite, e volta igual.
    const struct { const char* typed; const char* url; const char* shown; } servers[] = {
        {"salas.exemplo.com", "https://salas.exemplo.com", "salas.exemplo.com"},
        {" https://Salas.Exemplo.com:443/status ", "https://salas.exemplo.com", "salas.exemplo.com"},
        {"salas.exemplo.com:8443", "https://salas.exemplo.com:8443", "salas.exemplo.com:8443"},
        {"203.0.113.5:10000", "http://203.0.113.5:10000", "http://203.0.113.5:10000"},
        {"https://203.0.113.5", "https://203.0.113.5", "https://203.0.113.5"},
        {"http://[2001:db8::1]:10000", "http://[2001:db8::1]:10000", "http://[2001:db8::1]:10000"}};
    for (const auto& s : servers) {
        const auto url = ParseRoomServer(s.typed);
        assert(url && *url == QUrl(s.url) && FormatRoomServer(*url) == s.shown);
        const QString invite = FormatInvite("KXPT7M2Q", *url);
        assert(invite == QStringLiteral("KXPT-7M2Q@") + s.shown);
        assert(ParseInvite(invite)->server == *url && ParseInvite(invite)->room_id == "KXPT7M2Q");
        assert(RoomServerUrl(s.typed) == *url);
    }
    for (const QString& bad : {QString(), QString("isso não"), QString("ftp://a.com"), QString("https://eu@a.com"),
                               QString("https://"), QString(200, 'a') + ".com"}) {
        assert(!ParseRoomServer(bad) && RoomServerUrl(bad) == RoomServerUrl());
        assert(!ParseInvite("KXPT-7M2Q@" + bad));
    }
    for (const char* other : {"", "KXPT7M2", "KXPT7M2QQ", "KXPT7M20", "192.168.0.10", "100.64.0.1:24680", "pc.ts.net"}) {
        assert(!ParseInvite(other));
    }
}

void TestSession(const QUrl& server, const std::string& password) {
    std::cout << "[sessão " << (password.empty() ? "sem senha" : "com senha") << "] "
              << "entra pelo convite, recebe a folha, desenha, cai, volta e recebe o fim\n";
    const auto doc = PaintedSheet();
    CoopHost host;
    QString invite;
    QObject::connect(&host, &CoopHost::inviteReady, &host, [&](const QString& id) { invite = id; });
    QString error;
    const bool started = host.Start(OnlineConfig(server, doc, password), error);
    assert(started);
    const bool invited = WaitUntil([&]() { return !invite.isEmpty(); });
    assert(invited && host.RoomId() == invite && host.ServerPort() == 0);

    Guest guest;
    guest.client.Connect(GuestConfig(server, invite, password));
    const bool joined = WaitUntil([&]() { return guest.joined; });
    if (!joined) {
        std::cerr << "motivo: " << guest.ended.toStdString() << "\n";
    }
    assert(joined);
    const bool both_in = WaitUntil([&]() { return host.Peers().size() == 2; });
    assert(both_in);
    assert(TestHash::HashCanvasPixels(*guest.client.Document()) == TestHash::HashCanvasPixels(*doc));

    // Um traço de cada lado, e uma queda no meio.
    const auto stroke = [](CoopSession& session, Canvas& canvas, double y) {
        BrushParams brush;
        const int layer = canvas.GetLayer(0)->Id();
        const uint32_t ref = session.BeginLocalStroke(layer, brush, Color32(10, 20, 30, 255), StrokePoint{Vec2(20, y), 1.0});
        session.AddLocalPoint(ref, StrokePoint{Vec2(200, y), 1.0});
        session.EndLocalStroke(ref, layer, {});
    };
    const auto before = TestHash::HashCanvasPixels(*doc);
    host.SetRoomMode(RoomMode::Free);
    const bool free_mode = WaitUntil([&]() { return guest.client.Mode() == RoomMode::Free; });
    assert(free_mode);
    stroke(guest.client, *guest.client.Document(), 60);
    const bool drawn = WaitUntil([&]() { return TestHash::HashCanvasPixels(*doc) != before; });
    assert(drawn);
    guest.client.DebugDropConnection();
    const bool back = WaitUntil([&]() { return guest.client.IsActive() && !guest.client.IsReconnecting(); });
    assert(back);
    const bool same = WaitUntil([&]() {
        return TestHash::HashCanvasPixels(*guest.client.Document()) == TestHash::HashCanvasPixels(*doc);
    });
    assert(same);

    host.Leave();
    const bool told = WaitUntil([&]() { return !guest.ended.isEmpty(); });
    assert(told);
    std::cout << "    fim visto pelo convidado: " << guest.ended.toStdString() << "\n";
    assert(guest.ended == DescribeReject(RejectReason::HostClosed));
}

void TestWrongPassword(const QUrl& server) {
    std::cout << "[senha errada] o convidado fica de fora com o motivo certo\n";
    CoopHost host;
    QString error;
    const bool started = host.Start(OnlineConfig(server, PaintedSheet(), "certa"), error);
    assert(started && WaitUntil([&]() { return !host.RoomId().isEmpty(); }));
    Guest guest;
    guest.client.Connect(GuestConfig(server, host.RoomId(), "errada"));
    const bool refused = WaitUntil([&]() { return !guest.ended.isEmpty(); });
    assert(refused && !guest.joined && guest.ended == DescribeReject(RejectReason::WrongPassword));
    host.Leave();
}

void TestLongReply(DrawTest::FakeRoomServer& server) {
    std::cout << "[contrato] pedido de sala certo, e nenhuma mensagem passa de 64 KiB\n";
    assert(server.last_create["name"] == "Desenho livre" && server.last_create["host"] == "Ana");
    assert(server.last_create["capacity"].toInt() == 4 && server.last_create["listed"].toBool());
    assert(server.last_create["protocol"].toInt() == kProtocolVersion);
    assert(server.largest_message > 0 && server.largest_message <= 64 * 1024);
    const bool closed = WaitUntil([&]() { return server.closes >= 2; });
    assert(closed);
}

void TestHostComesBack(DrawTest::FakeRoomServer& server) {
    std::cout << "[queda do servidor] o anfitrião volta com a chave e o mesmo convite\n";
    CoopHost host;
    int invites = 0;
    QObject::connect(&host, &CoopHost::inviteReady, &host, [&]() { ++invites; });
    QString error;
    const bool started = host.Start(OnlineConfig(server.Url(), PaintedSheet(), ""), error);
    assert(started && WaitUntil([&]() { return invites == 1; }));
    assert(!server.last_create.contains("id"));
    server.host->Cut();
    const bool back = WaitUntil([&]() { return invites == 2; });
    assert(back && host.IsActive());
    assert(server.last_create["id"] == "KXPT7M2Q" && server.last_create["owner_key"] == "chave");
    host.Leave();
}

void TestRefusals(DrawTest::FakeRoomServer& server) {
    std::cout << "[recusas] o código do servidor vira um motivo legível\n";
    Guest lost;
    lost.client.Connect(GuestConfig(server.Url(), "AAAA2222", ""));
    const bool not_found = WaitUntil([&]() { return !lost.ended.isEmpty(); });
    assert(not_found && lost.ended == DescribeRoomError("room_not_found"));

    server.http_refusal = "429 Too Many Requests";
    Guest many;
    many.client.Connect(GuestConfig(server.Url(), "KXPT7M2Q", ""));
    const bool limited = WaitUntil([&]() { return !many.ended.isEmpty(); });
    assert(limited && many.ended == DescribeRoomError("rate_limited"));
    server.http_refusal.clear();

    server.refuse_host = "room_removed";
    CoopHost host;
    QString ended;
    QObject::connect(&host, &CoopSession::ended, &host, [&](const QString& reason) { ended = reason; });
    QString error;
    const bool started = host.Start(OnlineConfig(server.Url(), PaintedSheet(), ""), error);
    assert(started);
    const bool gone = WaitUntil([&]() { return !ended.isEmpty(); });
    assert(gone && ended == DescribeRoomError("room_removed") && !host.IsActive());
    server.refuse_host.clear();
}

// Uma sala aberta no servidor de mentira que engole o Close, como o Render.
struct ProxyRoom {
    DrawTest::FakeRoomServer server;
    CoopHost host;
    int invites = 0;
    int lost = 0;
    QString ended;

    ProxyRoom() {
        server.behind_proxy = true;
        QObject::connect(&host, &CoopHost::inviteReady, &host, [this]() { ++invites; });
        QObject::connect(&host, &CoopHost::roomServerLost, &host, [this]() { ++lost; });
        QObject::connect(&host, &CoopSession::ended, &host, [this](const QString& reason) { ended = reason; });
        QString error;
        const bool started = host.Start(OnlineConfig(server.Url(), PaintedSheet(), ""), error);
        assert(started);
    }
    void WaitOpen() {
        const bool open = WaitUntil([this]() { return invites == 1; });
        assert(open);
    }
};

constexpr int kAtOnceMs = 2000;   // no Render, esperar o Close custa uns 20 s

void TestGoodbye() {
    std::cout << "[despedida] pedida nas três rotas; fecha na hora, e cada lado volta\n";
    ProxyRoom room;
    room.WaitOpen();
    Guest guest;
    guest.client.Connect(GuestConfig(room.server.Url(), "KXPT7M2Q", ""));
    const bool joined = WaitUntil([&]() { return guest.joined; });
    assert(joined);
    assert(room.server.last_create["goodbye"].toBool() && room.server.last_join["goodbye"].toBool() &&
           room.server.last_channel["goodbye"].toBool());

    // Servidor reiniciando: as duas pontas da conversa fecham sem esperar o Close, e o convidado volta.
    const QPointer<DrawTest::ServerSocket> old_guest = room.server.guest;
    const QPointer<DrawTest::ServerSocket> old_channel = room.server.channel;
    old_guest->SayGoodbye(1001);
    old_channel->SayGoodbye(1001);
    const bool dropped = DrawTest::WaitFor([&]() { return !old_guest && !old_channel; }, kAtOnceMs);
    assert(dropped);
    const bool back = WaitUntil([&]() { return guest.client.IsActive() && !guest.client.IsReconnecting() &&
                                               room.host.Peers().size() == 2; });
    assert(back && guest.ended.isEmpty());

    // O controle também, e a sala volta com a chave.
    const QPointer<DrawTest::ServerSocket> old_host = room.server.host;
    old_host->SayGoodbye(1001);
    const bool control_dropped = DrawTest::WaitFor([&]() { return !old_host; }, kAtOnceMs);
    assert(control_dropped);
    const bool reopened = WaitUntil([&]() { return room.invites == 2; });
    assert(reopened && room.lost == 1 && room.server.last_create["owner_key"] == "chave");
    room.host.Leave();
}

void TestHostReplaced() {
    std::cout << "[despedida 1008] quem perdeu a sala para outra conexão não a toma de volta\n";
    ProxyRoom room;
    room.WaitOpen();
    room.server.host->SayGoodbye(1008);
    const bool over = DrawTest::WaitFor([&]() { return !room.ended.isEmpty(); }, kAtOnceMs);
    assert(over && room.ended == DescribeRoomError(kRoomReplaced));
    DrawTest::WaitFor([]() { return false; }, 1500);   // mais que a primeira espera para voltar
    assert(room.server.creates == 1);
}

void TestControlError() {
    std::cout << "[erro no controle] vale na hora, sem esperar o Close\n";
    ProxyRoom room;
    room.WaitOpen();
    room.server.host->SendText({{"type", "error"}, {"code", "room_removed"}, {"message", "x"}});
    const bool over = DrawTest::WaitFor([&]() { return !room.ended.isEmpty(); }, kAtOnceMs);
    assert(over && room.ended == DescribeRoomError("room_removed") && room.server.creates == 1);

    DrawTest::FakeRoomServer server;
    server.behind_proxy = true;
    CoopHost host;
    QStringList invites;
    QObject::connect(&host, &CoopHost::inviteReady, &host, [&](const QString& id) { invites << id; });
    QString error;
    const bool started = host.Start(OnlineConfig(server.Url(), PaintedSheet(), ""), error);
    assert(started && WaitUntil([&]() { return invites.size() == 1; }));
    server.host->SendText({{"type", "error"}, {"code", "owner_key_invalid"}, {"message", "x"}});
    const bool renewed = WaitUntil([&]() { return invites.size() == 2; });
    assert(renewed && !server.last_create.contains("id"));   // sala nova, sem a chave velha
    host.Leave();
}

// O fim da conversa grudado no último binário, com e sem teto de leitura: os bytes vêm antes do fim.
void TestGoodbyeKeepsLastBytes() {
    std::cout << "[despedida grudada] o último binário é entregue antes do fim\n";
    const QByteArray last(300 * 1024, 'u');
    for (const qint64 limit : {qint64{0}, qint64{64 * 1024}}) {
        DrawTest::FakeRoomServer server;
        server.behind_proxy = true;
        CoopHost host;
        QString error;
        const bool started = host.Start(OnlineConfig(server.Url(), PaintedSheet(), ""), error);
        assert(started && WaitUntil([&]() { return !host.RoomId().isEmpty(); }));
        std::unique_ptr<RoomTransport> link(RoomTransport::ForGuest(server.Url(), "KXPT7M2Q"));
        link->SetReadBufferBytes(limit);
        QByteArray got;
        QByteArray at_close;
        int closed = 0;
        bool reading = false;
        QObject::connect(link.get(), &CoopTransport::ReadyRead, link.get(), [&]() {
            assert(closed == 0);
            got += reading ? link->Read(16 * 1024) : QByteArray();
        });
        QObject::connect(link.get(), &CoopTransport::Closed, link.get(), [&]() {
            ++closed;
            at_close = link->Read(last.size());
        });
        link->Open();
        const bool open = WaitUntil([&]() { return link->IsOpen() && server.guest; });
        assert(open);
        (void)link->Read(last.size());   // o que o anfitrião já tiver dito não interessa aqui
        got.clear();
        reading = true;
        QByteArray glued;
        for (qsizetype at = 0; at < last.size(); at += 60 * 1024) {
            glued += DrawTest::ServerSocket::Frame(0x82, last.mid(at, 60 * 1024));
        }
        server.guest->SendRaw(glued + DrawTest::ServerSocket::Goodbye(1000));
        const bool ended = DrawTest::WaitFor([&]() {
            got += closed == 0 ? link->Read(16 * 1024) : QByteArray();
            return closed > 0;
        }, kAtOnceMs);
        assert(ended && closed == 1 && link->FailureReason().isEmpty());
        assert((got + at_close).endsWith(last));
    }
}

void TestHostClosedBehindProxy() {
    std::cout << "[sala encerrada] o aviso grudado na despedida chega, e o convidado não tenta voltar\n";
    ProxyRoom room;
    room.WaitOpen();
    Guest guest;
    guest.client.Connect(GuestConfig(room.server.Url(), "KXPT7M2Q", ""));
    const bool joined = WaitUntil([&]() { return guest.joined; });
    assert(joined);
    // O servidor junta o último binário do anfitrião com a despedida, numa escrita só.
    const QPointer<DrawTest::ServerSocket> to = room.server.guest;
    bool glued = false;
    room.server.channel->on_binary = [&](const QByteArray& bytes) {
        glued = true;
        if (to) {
            to->SendRaw(DrawTest::ServerSocket::Frame(0x82, bytes) + DrawTest::ServerSocket::Goodbye(1000));
        }
    };
    room.host.Leave();
    const bool told = DrawTest::WaitFor([&]() { return !guest.ended.isEmpty(); }, kAtOnceMs);
    assert(glued && told && guest.ended == DescribeReject(RejectReason::HostClosed) && !guest.client.IsReconnecting());
}

void TestBackpressure() {
    std::cout << "[contrapressão] sem ninguém lendo, quem manda espera e nada se perde\n";
    constexpr qint64 kLimit = 64 * 1024;
    constexpr int kMessages = 400;
    const QByteArray message(48 * 1024, 'x');
    QTcpServer server;
    const bool listening = server.listen(QHostAddress::LocalHost);
    assert(listening);
    QPointer<DrawTest::ServerSocket> peer;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
        new DrawTest::ServerSocket(server.nextPendingConnection(), [&](DrawTest::ServerSocket* ready) {
            ready->Accept();
            peer = ready;
        });
    });
    WebSocketLink link(QUrl(QStringLiteral("ws://127.0.0.1:%1/x").arg(server.serverPort())));
    link.SetReadBufferBytes(kLimit);
    link.Open();
    const bool open = WaitUntil([&]() { return link.IsOpen() && peer; });
    assert(open);
    for (int i = 0; i < kMessages; ++i) {
        peer->SendFrame(0x82, message);
    }
    peer->SendFrame(0x89, "oi");
    DrawTest::WaitFor([]() { return false; }, 300);
    const qint64 total = qint64{kMessages} * message.size();
    std::cout << "    guardado aqui: " << link.BytesAvailable() << ", ainda no servidor: " << peer->Waiting() << "\n";
    assert(link.BytesAvailable() <= kLimit && peer->Waiting() > total / 4);

    qint64 got = 0;
    const bool all = WaitUntil([&]() {
        got += link.Read(kLimit).size();
        return got == total && peer->pongs == 1;
    });
    assert(all);
}

void TestHostileServer() {
    std::cout << "[resposta torta] quadro inválido derruba a conexão sem entregar nada\n";
    const QList<QByteArray> replies = {
        QByteArray("\x82\x85\0\0\0\0abcde", 11),         // servidor não pode mascarar
        QByteArray("\xC2\x01x", 3),                        // bit reservado
        QByteArray("\x80\x01x", 3),                        // continuação do nada
        QByteArray("\x89\x7E\x01\x00", 4),               // ping grande demais
        QByteArray("\x82\x7F\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF", 10),   // tamanho absurdo
        QByteArray("\x83\x01x", 3),                        // código desconhecido
    };
    for (const QByteArray& reply : replies) {
        QTcpServer server;
        const bool listening = server.listen(QHostAddress::LocalHost);
        assert(listening);
        QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
            new DrawTest::ServerSocket(server.nextPendingConnection(), [&](DrawTest::ServerSocket* ready) {
                ready->Accept();
                ready->SendRaw(reply);
            });
        });
        WebSocketLink link(QUrl(QStringLiteral("ws://127.0.0.1:%1/x").arg(server.serverPort())));
        int closed = 0;
        QObject::connect(&link, &WebSocketLink::Closed, &link, [&]() { ++closed; });
        link.Open();
        const bool dropped = WaitUntil([&]() { return closed > 0; });
        assert(dropped && closed == 1 && link.BytesAvailable() == 0);
    }
}

void TestList(DrawTest::FakeRoomServer& server) {
    std::cout << "[lista] lê as salas e deixa de fora a que vem torta\n";
    server.list_json = R"({"version":1,"rooms":[
        {"id":"KXPT7M2Q","name":"Livre","host":"Ana","people":3,"capacity":8,"locked":true,"protocol":15,"novo":1},
        {"id":"curto","name":"X","host":"Y","people":1,"capacity":8,"locked":false,"protocol":15},
        {"id":"AAAA2222","name":"","host":"Y","people":1,"capacity":8,"locked":false,"protocol":15}]})";
    RoomDirectory directory(server.Url());
    int updates = 0;
    QObject::connect(&directory, &RoomDirectory::Updated, &directory, [&]() { ++updates; });
    directory.Refresh();
    const bool updated = WaitUntil([&]() { return updates == 1; });
    assert(updated && directory.Rooms().size() == 1);
    const OnlineRoom& room = directory.Rooms().front();
    assert(room.id == "KXPT7M2Q" && room.name == "Livre" && room.locked && room.people == 3 && !room.IsFull());
    assert(!ParseRoomList("nada") && !ParseRoomList(R"({"version":2,"rooms":[]})"));
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (qEnvironmentVariableIsSet("DRAW_ROOM_SERVER")) {
        TestSession(RoomServerUrl(), "");
        TestSession(RoomServerUrl(), "segredo");
        TestWrongPassword(RoomServerUrl());
        std::cout << "OK (servidor externo)\n";
        return 0;
    }
    TestInvite();
    DrawTest::FakeRoomServer server;
    assert(server.listening);
    TestSession(server.Url(), "");
    TestSession(server.Url(), "segredo");
    TestLongReply(server);
    TestWrongPassword(server.Url());
    TestHostComesBack(server);
    TestRefusals(server);
    TestGoodbye();
    TestHostReplaced();
    TestControlError();
    TestGoodbyeKeepsLastBytes();
    TestHostClosedBehindProxy();
    TestBackpressure();
    TestHostileServer();
    TestList(server);
    std::cout << "OK\n";
    return 0;
}
