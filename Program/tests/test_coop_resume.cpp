// F35 — Draw Coop: retomar depois de queda de conexão, pela REDE (loopback TCP).
// Critério do gate: cortando o socket em momentos diferentes, depois de reconectar os documentos do
// Host e do convidado ficam iguais, sem ação duplicada nem perdida.

#include "brush/brush_engine.hpp"
#include "event_wait.hpp"
#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "net/coop_auth.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpSocket>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitTimeoutMs = 8000;
constexpr int kEventSliceMs = 5;
constexpr int kTestAckDelayMs = 20;
constexpr int kTestReconnectBaseMs = 30;
constexpr int kTestReconnectMaxMs = 200;
constexpr int kTestLayerChecksumMs = 200;
constexpr char kPassword[] = "tinta";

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

void Pump(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        DrawTest::PumpEventsFor(kEventSliceMs);
    }
}

BrushParams Pen() {
    BrushParams p;
    p.size = 12.0;
    p.hardness = 0.8;
    p.spacing = 0.08;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

std::vector<StrokePoint> MakeStroke(double x0, double y0, double dx, double dy, int count = 30) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < count; ++i) {
        pts.emplace_back(Vec2(x0 + dx * i, y0 + dy * i), 0.8, 0.0, 0.0, i * 16.0);
    }
    return pts;
}

std::shared_ptr<Canvas> MakeDocument() {
    auto doc = std::make_shared<Canvas>(700, 500, 300.0);
    for (int y = 60; y < 200; ++y) {
        for (int x = 60; x < 400; ++x) {
            doc->ActiveLayer()->Grid().SetPixel(x, y, Color32(40, 90, 210, 255));
        }
    }
    return doc;
}

// O mesmo traço, direto no motor, sem rede: é o que o Host tem de produzir (I8).
void PaintDirect(Canvas& doc, int32_t layer_id, const std::vector<StrokePoint>& pts, Color32 color) {
    BrushEngine engine;
    engine.SetParams(Pen());
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(layer_id);
    engine.BeginStroke(doc, pts.front());
    for (size_t i = 1; i < pts.size(); ++i) {
        engine.UpdateStroke(doc, pts[i]);
    }
    engine.EndStroke(doc);
}

// Um traço local em andamento, como a UI faz: prévia no documento e os mesmos pontos para a sessão.
// Em passos, para cortar a conexão no meio.
class LiveStroke {
public:
    LiveStroke(CoopSession& session, int32_t layer_id, std::vector<StrokePoint> pts, Color32 color)
        : session_(session), layer_id_(layer_id), pts_(std::move(pts)) {
        engine_.SetParams(Pen());
        engine_.SetActiveColor(color);
        engine_.SetStabilizerLevel(0);
        engine_.SetTargetLayerId(layer_id);
        engine_.BeginStroke(*session_.Document(), pts_.front());
        ref_ = session_.BeginLocalStroke(layer_id, Pen(), color, pts_.front());
        session_.TrackLocalStroke(ref_, layer_id, &engine_.StrokeOldTiles());
    }
    void Advance(size_t upto) {
        for (; next_ < upto && next_ < pts_.size(); ++next_) {
            engine_.UpdateStroke(*session_.Document(), pts_[next_]);
            session_.AddLocalPoint(ref_, pts_[next_]);
        }
    }
    void Finish() {
        Advance(pts_.size());
        engine_.EndStroke(*session_.Document());
        session_.EndLocalStroke(ref_, layer_id_, engine_.StrokeOldTiles());
    }

private:
    CoopSession& session_;
    int32_t layer_id_;
    std::vector<StrokePoint> pts_;
    BrushEngine engine_;
    uint32_t ref_ = 0;
    size_t next_ = 1;
};

void PaintViaSession(CoopSession& session, int32_t layer_id, const std::vector<StrokePoint>& pts,
                     Color32 color) {
    LiveStroke stroke(session, layer_id, pts, color);
    stroke.Finish();
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    bool ended = false;
    QString end_reason;
    int reloads = 0;
    bool rtt_measured = false;
    int rejections = 0;
    int peers_left = 0;
    std::vector<std::pair<int, bool>> links;   // (peer_id, online) na ordem em que chegaram
    int snapshot_percent = -1;
    std::function<void(int)> on_snapshot_progress;

    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopClient::networkLatencyUpdated,
                         [this](int, int) { rtt_measured = true; });
        QObject::connect(client.get(), &CoopSession::ended, [this](const QString& reason) {
            ended = true;
            end_reason = reason;
        });
        QObject::connect(client.get(), &CoopSession::documentReloaded, [this]() { ++reloads; });
        QObject::connect(client.get(), &CoopSession::editRejected, [this](const QString&) { ++rejections; });
        QObject::connect(client.get(), &CoopSession::remotePeerLeft, [this](quint16) { ++peers_left; });
        QObject::connect(client.get(), &CoopSession::remotePeerLink,
                         [this](quint16 id, bool online) { links.emplace_back(id, online); });
        QObject::connect(client.get(), &CoopSession::networkNotice,
                         [this](NetworkNoticeKind kind, const QString&, int percent) {
                             if (kind == NetworkNoticeKind::Progress && percent != snapshot_percent) {
                                 snapshot_percent = percent;
                                 if (on_snapshot_progress) {
                                     on_snapshot_progress(percent);
                                 }
                             }
                         });
    }
    static ClientConfig Config(uint16_t port, const std::string& nick) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        cfg.timeouts.ack_delay_ms = kTestAckDelayMs;
        cfg.timeouts.reconnect_base_ms = kTestReconnectBaseMs;
        cfg.timeouts.reconnect_max_ms = kTestReconnectMaxMs;
        return cfg;
    }
    void Join(const ClientConfig& cfg) {
        client->Connect(cfg);
        // Entrada concluída dos dois lados: o Pong do RTT inicial só chega depois de o Host
        // processar o Ready. Só `joined` deixa uma janela em que o Host ainda está na entrada, e um
        // corte ali recarrega o documento em vez de retomar.
        assert(WaitUntil([this]() { return joined && rtt_measured; }));
    }
    void Join(uint16_t port, const std::string& nick) { Join(Config(port, nick)); }
    [[nodiscard]] bool Online() const { return client->IsActive() && !client->IsReconnecting(); }
    // Conectado, com tudo que mandou já confirmado pelo Host.
    [[nodiscard]] bool Settled() const { return Online() && client->PendingResendFrames() == 0; }
};

HostConfig MakeHostConfig(const std::shared_ptr<Canvas>& doc, RoomMode mode = RoomMode::Free) {
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = mode;
    cfg.document = doc;
    cfg.timeouts.layer_checksum_ms = kTestLayerChecksumMs;
    cfg.timeouts.ack_delay_ms = kTestAckDelayMs;
    return cfg;
}

void StartHost(CoopHost& host, const HostConfig& cfg) {
    QString error;
    const bool started = host.Start(cfg, error);
    assert(started);
    (void)started;
}

// Participante "cru": fala o protocolo à mão, para mandar o que um cliente normal nunca mandaria.
class RawGuest {
public:
    void Connect(uint16_t port) {
        socket_.connectToHost("127.0.0.1", port);
        const bool connected = socket_.waitForConnected(kWaitTimeoutMs);
        assert(connected);
        (void)connected;
    }
    void Send(MsgType type, const Bytes& payload = {}) {
        const Bytes frame = EncodeFrame(type, payload);
        socket_.write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
        socket_.flush();
    }
    void Read() {
        const QByteArray chunk = socket_.readAll();
        decoder_.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()), static_cast<size_t>(chunk.size()));
        Frame frame;
        while (decoder_.Next(frame) == FrameDecoder::Result::FrameReady) {
            if (counting_ && IsReliableFromHost(frame.type)) {
                ++reliable_received_;
            }
            // O fluxo confiável do Host começa depois do documento, ou segue logo após um Resumed
            // sem documento (os quadros reenviados vêm colados nele).
            if (frame.type == MsgType::SnapshotEnd) {
                counting_ = true;
            } else if (frame.type == MsgType::Resumed) {
                const auto resumed = DecodeResumed(frame.payload);
                counting_ = resumed && !resumed->snapshot;
            }
            frames_.push_back(std::move(frame));
        }
    }
    [[nodiscard]] size_t Count(MsgType type) {
        Read();
        size_t count = 0;
        for (const Frame& frame : frames_) {
            count += (frame.type == type) ? 1 : 0;
        }
        return count;
    }
    [[nodiscard]] const Frame* Last(MsgType type) {
        Read();
        for (auto it = frames_.rbegin(); it != frames_.rend(); ++it) {
            if (it->type == type) {
                return &*it;
            }
        }
        return nullptr;
    }
    bool WaitFor(MsgType type, size_t at_least = 1) {
        return WaitUntil([&]() { return Count(type) >= at_least; });
    }
    // Entra na sala como um participante normal e fica pronto.
    void Join(uint16_t port, const std::string& nick) {
        nick_ = nick;
        Connect(port);
        const Nonce client_nonce = RandomNonce();
        Send(MsgType::Hello, Encode(HelloMsg{kCoopAppVersion, nick, client_nonce}));
        Authenticate(client_nonce);
        assert(WaitFor(MsgType::Welcome));
        const auto welcome = DecodeWelcome(Last(MsgType::Welcome)->payload);
        assert(welcome);
        peer_id_ = welcome->peer_id;
        token_ = welcome->session_token;
        assert(WaitFor(MsgType::SnapshotEnd));
        Send(MsgType::Ready);
    }
    // Volta com o token de outra conexão. Devolve o Resumed (ou nullopt se o Host recusou).
    std::optional<ResumedMsg> Resume(uint16_t port, const std::string& nick, const Nonce& token,
                                     uint64_t received, const std::string& password = kPassword) {
        nick_ = nick;
        Connect(port);
        const Nonce client_nonce = RandomNonce();
        Send(MsgType::Resume, Encode(ResumeMsg{kCoopAppVersion, nick, client_nonce, token, received}));
        if (!WaitUntil([&]() { return Count(MsgType::Challenge) + Count(MsgType::Reject) > 0; }) ||
            Count(MsgType::Challenge) == 0) {
            return std::nullopt;   // recusado antes do desafio
        }
        Authenticate(client_nonce, password);
        const bool answered = WaitUntil([&]() {
            return Count(MsgType::Resumed) + Count(MsgType::Reject) + Count(MsgType::Welcome) > 0;
        });
        assert(answered);
        (void)answered;
        const Frame* resumed = Last(MsgType::Resumed);
        return resumed ? DecodeResumed(resumed->payload) : std::nullopt;
    }
    void Cut() { socket_.abort(); }
    [[nodiscard]] bool Disconnected() {
        Read();
        return socket_.state() == QAbstractSocket::UnconnectedState;
    }
    [[nodiscard]] uint16_t PeerId() const { return peer_id_; }
    [[nodiscard]] const Nonce& Token() const { return token_; }
    [[nodiscard]] uint64_t ReliableReceived() {
        Read();
        return reliable_received_;
    }

private:
    void Authenticate(const Nonce& client_nonce, const std::string& password = kPassword) {
        assert(WaitFor(MsgType::Challenge));
        const auto challenge = DecodeChallenge(Last(MsgType::Challenge)->payload);
        assert(challenge);
        Send(MsgType::Auth, Encode(AuthMsg{ComputeAuthProof(password, challenge->host_nonce, client_nonce)}));
    }
    [[nodiscard]] RejectReason RejectedWith() {
        const Frame* frame = Last(MsgType::Reject);
        const auto reject = frame ? DecodeReject(frame->payload) : std::nullopt;
        assert(reject);
        return reject->reason;
    }

public:
    [[nodiscard]] RejectReason WaitRejected() {
        const bool rejected = WaitFor(MsgType::Reject);
        assert(rejected);
        (void)rejected;
        return RejectedWith();
    }

private:

    QTcpSocket socket_;
    FrameDecoder decoder_;
    std::vector<Frame> frames_;
    std::string nick_;
    Nonce token_{};
    uint16_t peer_id_ = 0;
    uint64_t reliable_received_ = 0;
    bool counting_ = false;
};

// Um traço inteiro em quadros crus: começo, pontos e fim, com o client_ref dado.
void SendRawStroke(RawGuest& raw, uint32_t ref, int32_t layer_id, const std::vector<StrokePoint>& pts,
                   Color32 color) {
    StrokeBeginMsg begin;
    begin.client_ref = ref;
    begin.layer_id = layer_id;
    begin.params = Pen();
    begin.color = color;
    raw.Send(MsgType::StrokeBegin, Encode(begin));
    StrokePointsMsg points;
    points.client_ref = ref;
    points.points = pts;
    raw.Send(MsgType::StrokePoints, Encode(points));
    StrokeEndMsg end;
    end.client_ref = ref;
    raw.Send(MsgType::StrokeEnd, Encode(end));
}

uint64_t Hash(const Canvas& canvas) {
    return TestHash::HashCanvasPixels(canvas);
}

bool SameDocument(CoopHost& host, const Guest& guest) {
    const auto doc = guest.client->Document();
    return doc && doc->LayerCount() == host.Document()->LayerCount() && Hash(*doc) == Hash(*host.Document());
}

} // namespace

// Teste 1: o Ack esvazia as filas dos dois lados (nada fica guardado depois de confirmado).
static void TestAcksDrainBothQueues() {
    std::cout << "[Teste 1] Ack: as filas de reenvio dos dois lados esvaziam..." << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    Guest ana;
    ana.Join(host.ServerPort(), "Ana");
    const int base = doc->GetLayer(0)->Id();
    const uint16_t ana_id = ana.client->LocalPeerId();

    PaintViaSession(*ana.client, base, MakeStroke(80, 80, 6, 3), Color32(220, 30, 30, 255));
    assert(ana.client->PendingResendFrames() > 0);   // enviado, ainda sem confirmação
    PaintViaSession(host, base, MakeStroke(70, 150, 8, 0), Color32(0, 0, 0, 255));
    assert(WaitUntil([&]() { return SameDocument(host, ana); }));
    assert(WaitUntil([&]() { return ana.Settled() && host.PendingResendFrames(ana_id) == 0; }));
    assert(ana.client->QueuedActions() == 0);
    host.Leave();
}

// Teste 2: corte no MEIO de um traço. O Host continua o traço do ponto exato em que parou: o
// resultado é igual ao do mesmo traço pintado direto no motor, sem rede.
static void TestCutInTheMiddleOfAStroke() {
    std::cout << "[Teste 2] Corte no meio de um traço: continua do ponto exato (I8)..." << std::endl;
    for (const bool cut_on_host : {false, true}) {
        auto doc = MakeDocument();
        auto reference = MakeDocument();
        CoopHost host;
        StartHost(host, MakeHostConfig(doc));
        Guest ana;
        ana.Join(host.ServerPort(), "Ana");
        const int base = doc->GetLayer(0)->Id();
        const uint16_t ana_id = ana.client->LocalPeerId();
        const std::vector<StrokePoint> points = MakeStroke(60, 60, 9, 6, 60);
        const Color32 color(220, 30, 30, 255);

        LiveStroke stroke(*ana.client, base, points, color);
        stroke.Advance(20);
        Pump(40);   // parte do traço chega ao Host
        if (cut_on_host) {
            host.DebugDropPeer(ana_id);
        } else {
            ana.client->DebugDropConnection();
        }
        stroke.Advance(45);   // segue pintando fora do ar: vai para a fila
        assert(WaitUntil([&]() { return ana.client->IsReconnecting() || ana.Online(); }));
        stroke.Finish();

        assert(WaitUntil([&]() { return ana.Settled(); }));
        assert(!ana.ended && ana.reloads == 0);
        assert(ana.client->LocalPeerId() == ana_id);       // o mesmo participante
        assert(WaitUntil([&]() { return SameDocument(host, ana); }));
        PaintDirect(*reference, reference->GetLayer(0)->Id(), points, color);
        assert(Hash(*host.Document()) == Hash(*reference));   // nem ponto a mais, nem a menos
        assert(host.SuspendedCount() == 0 && host.ConnectionCount() == 1);
        host.Leave();
    }
}

// Teste 3: várias ações feitas fora do ar (traços, camada nova, desfazer) chegam em ordem na volta.
static void TestQueuedActionsReplayInOrder() {
    std::cout << "[Teste 3] Várias ações na fila: reenviadas em ordem, uma vez cada..." << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    const int base = doc->GetLayer(0)->Id();
    const uint16_t ana_id = ana.client->LocalPeerId();

    // Cada traço num ladrilho diferente: o desfazer não pode esbarrar em edição mais nova no mesmo
    // ladrilho (isso é recusa por conflito, outro assunto).
    PaintViaSession(*ana.client, base, MakeStroke(20, 20, 5, 3), Color32(220, 30, 30, 255));
    assert(WaitUntil([&]() { return ana.Settled() && ana.client->CanUndoInSession(); }));
    const size_t layers_before = doc->LayerCount();

    // A queda derruba as duas pontas, como um cabo arrancado: o Host trata a dele (já na fila de
    // eventos) antes de qualquer coisa da reconexão da Ana, que só começa depois. Cortando só o
    // lado da Ana, o que chega primeiro ao Host (o aviso de queda do socket antigo ou a reconexão
    // dela) depende do sistema: no Windows/Wine a reconexão ganha, o Host retoma sem ter suspendido
    // ninguém e a Bia só recebe o aviso de volta.
    host.DebugDropPeer(ana_id);
    ana.client->DebugDropConnection();
    assert(ana.client->IsReconnecting());
    PaintViaSession(*ana.client, base, MakeStroke(60, 300, 5, 2), Color32(20, 160, 60, 255));
    ana.client->RequestAddLayer("Da Ana", base);
    PaintViaSession(*ana.client, base, MakeStroke(300, 60, 2, 5), Color32(120, 0, 160, 255));
    ana.client->RequestUndo();   // desfaz o traço de antes da queda
    assert(ana.client->QueuedActions() == 4);
    // Enquanto isso a sala segue: o Host pinta e a Bia também.
    PaintViaSession(host, base, MakeStroke(300, 300, 6, 2), Color32(0, 0, 0, 255));
    PaintViaSession(*bia.client, base, MakeStroke(520, 40, 3, 6), Color32(250, 200, 0, 255));

    assert(WaitUntil([&]() { return ana.Settled() && bia.Settled(); }));
    assert(WaitUntil([&]() { return SameDocument(host, ana) && SameDocument(host, bia); }));
    assert(doc->LayerCount() == layers_before + 1);            // a camada entrou uma vez só
    assert(ana.client->LocalPeerId() == ana_id && ana.reloads == 0 && ana.rejections == 0);
    assert(ana.client->QueuedActions() == 0);
    // O traço de antes da queda foi mesmo desfeito: o ladrilho dele voltou ao que era.
    auto reference = MakeDocument();
    const int ref_base = reference->GetLayer(0)->Id();
    PaintDirect(*reference, ref_base, MakeStroke(60, 300, 5, 2), Color32(20, 160, 60, 255));
    PaintDirect(*reference, ref_base, MakeStroke(300, 60, 2, 5), Color32(120, 0, 160, 255));
    PaintDirect(*reference, ref_base, MakeStroke(300, 300, 6, 2), Color32(0, 0, 0, 255));
    PaintDirect(*reference, ref_base, MakeStroke(520, 40, 3, 6), Color32(250, 200, 0, 255));
    reference->AddLayer("Da Ana", LayerType::Raster);
    reference->GetLayer(1)->SetId(doc->GetLayer(1)->Id());
    assert(Hash(*host.Document()) == Hash(*reference));
    // A camada criada fora do ar é da Ana.
    assert(host.OwnerOf(doc->GetLayer(1)->Id()) == ana_id);
    assert(bia.peers_left == 0);                               // para a Bia, a Ana nunca saiu
    assert(bia.links.size() == 2 && bia.links[0] == std::make_pair(static_cast<int>(ana_id), false) &&
           bia.links[1] == std::make_pair(static_cast<int>(ana_id), true));
    host.Leave();
}

// Teste 4: corte no meio de uma operação de camada — antes de o pedido sair e depois de o Host já
// ter aplicado (a resposta se perde). Nos dois casos a camada entra exatamente uma vez.
static void TestCutDuringLayerOperation() {
    std::cout << "[Teste 4] Corte no meio de uma operação de camada: aplicada uma vez só..." << std::endl;
    for (const bool after_host_applied : {false, true}) {
        auto doc = MakeDocument();
        CoopHost host;
        StartHost(host, MakeHostConfig(doc));
        Guest ana;
        ana.Join(host.ServerPort(), "Ana");
        const int base = doc->GetLayer(0)->Id();
        assert(WaitUntil([&]() { return ana.Settled(); }));
        const size_t layers_before = doc->LayerCount();

        ana.client->RequestAddLayer("Nova", base);
        if (after_host_applied) {
            assert(WaitUntil([&]() { return doc->LayerCount() == layers_before + 1; }));
        }
        ana.client->DebugDropConnection();
        assert(WaitUntil([&]() { return ana.Settled(); }));
        assert(WaitUntil([&]() { return SameDocument(host, ana); }));
        assert(doc->LayerCount() == layers_before + 1);
        assert(ana.client->Document()->LayerCount() == layers_before + 1);
        assert(host.OwnerOf(doc->GetLayer(1)->Id()) == ana.client->LocalPeerId());
        assert(ana.reloads == 0 && ana.rejections == 0);
        host.Leave();
    }
}

std::shared_ptr<Canvas> MakeLargeDocument() {
    // Ruído não comprime: o documento passa de vários pedaços de 1 MiB no envio.
    constexpr int kSize = 1100;
    auto doc = std::make_shared<Canvas>(kSize, kSize, 300.0);
    uint32_t seed = 12345u;
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            seed = seed * 1664525u + 1013904223u;
            doc->ActiveLayer()->Grid().SetPixel(
                x, y, Color32(static_cast<uint8_t>(seed >> 24), static_cast<uint8_t>(seed >> 16),
                              static_cast<uint8_t>(seed >> 8), 255));
        }
    }
    return doc;
}

// Teste 5: corte DURANTE o snapshot de entrada. O convidado volta com o token do Welcome e recebe o
// documento de novo; enquanto isso o Host já mudou o documento.
static void TestCutDuringSnapshot() {
    std::cout << "[Teste 5] Corte durante o snapshot: recebe o documento de novo e entra..." << std::endl;
    constexpr int kCutAtPercent = 30;
    auto doc = MakeLargeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    Guest ana;
    bool cut = false;
    ana.on_snapshot_progress = [&](int percent) {
        if (!cut && percent >= kCutAtPercent && percent < 100) {
            cut = true;
            ana.client->DebugDropConnection();
        }
    };
    ana.client->Connect(Guest::Config(host.ServerPort(), "Ana"));
    assert(WaitUntil([&]() { return cut; }));
    assert(!ana.joined && ana.client->IsReconnecting());
    const int base = doc->GetLayer(0)->Id();
    PaintViaSession(host, base, MakeStroke(100, 100, 9, 6), Color32(0, 0, 0, 255));

    assert(WaitUntil([&]() { return ana.joined; }, 3 * kWaitTimeoutMs));
    assert(WaitUntil([&]() { return ana.Settled(); }));
    assert(WaitUntil([&]() { return SameDocument(host, ana); }));
    assert(!ana.ended && ana.reloads == 0);   // foi a primeira carga: nada a recarregar
    assert(WaitUntil([&]() { return host.ConnectionCount() == 1 && host.SuspendedCount() == 0; }));
    assert(WaitUntil([&]() { return host.Peers().size() == 2; }));   // o Ready dela chega em seguida
    // E a sessão funciona normalmente depois.
    PaintViaSession(*ana.client, base, MakeStroke(300, 500, 8, -5), Color32(220, 30, 30, 255));
    assert(WaitUntil([&]() { return ana.Settled() && SameDocument(host, ana); }));
    host.Leave();
}

// Teste 6: a mesma mensagem entregue duas vezes não muda nada (o pedido repetido é ignorado).
static void TestDuplicateDeliveryChangesNothing() {
    std::cout << "[Teste 6] Mensagem entregue duas vezes não muda nada..." << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    RawGuest raw;
    raw.Join(host.ServerPort(), "Cru");
    assert(WaitUntil([&]() { return host.Peers().size() == 2; }));
    const int base = doc->GetLayer(0)->Id();
    const std::vector<StrokePoint> points = MakeStroke(80, 250, 6, 3);
    const Color32 color(220, 30, 30, 255);

    SendRawStroke(raw, 1, base, points, color);
    assert(raw.WaitFor(MsgType::Commit, 1));
    auto reference = MakeDocument();
    PaintDirect(*reference, reference->GetLayer(0)->Id(), points, color);
    assert(Hash(*doc) == Hash(*reference));

    SendRawStroke(raw, 1, base, points, color);          // o mesmo traço, de novo
    const size_t layers_before = doc->LayerCount();
    const LayerOpRequestMsg add{2, LayerOpKind::Add, "Uma só", base, LayerType::Raster};
    raw.Send(MsgType::LayerOpRequest, Encode(add));
    raw.Send(MsgType::LayerOpRequest, Encode(add));      // o mesmo pedido de camada, de novo
    assert(raw.WaitFor(MsgType::LayerOp, 1));
    SendRawStroke(raw, 1, base, points, color);          // um pedido antigo depois de um mais novo
    Pump(150);

    assert(raw.Count(MsgType::Commit) == 1 && raw.Count(MsgType::LayerOp) == 1);
    assert(raw.Count(MsgType::Rejected) == 0);
    assert(doc->LayerCount() == layers_before + 1);
    reference->AddLayer("Uma só", LayerType::Raster);
    reference->GetLayer(1)->SetId(doc->GetLayer(1)->Id());
    assert(Hash(*doc) == Hash(*reference));               // os pixels do traço, uma vez só
    assert(!raw.Disconnected());
    host.Leave();
}

// Teste 7: o histórico do Host para quem caiu estourou. Ele manda o documento inteiro, e a fila do
// convidado é reenviada por cima.
static void TestHostHistoryOverflowFallsBackToSnapshot() {
    std::cout << "[Teste 7] Histórico do Host estourado: documento inteiro e a fila por cima..." << std::endl;
    constexpr size_t kTinyHistoryFrames = 6;
    constexpr int kSlowReconnectMs = 400;
    auto doc = MakeDocument();
    auto reference = MakeDocument();
    CoopHost host;
    HostConfig host_cfg = MakeHostConfig(doc);
    host_cfg.resend.max_frames = kTinyHistoryFrames;
    StartHost(host, host_cfg);
    Guest ana;
    ClientConfig ana_cfg = Guest::Config(host.ServerPort(), "Ana");
    ana_cfg.timeouts.reconnect_base_ms = kSlowReconnectMs;
    ana_cfg.timeouts.reconnect_max_ms = kSlowReconnectMs;
    ana.Join(ana_cfg);
    const int base = doc->GetLayer(0)->Id();
    const int ref_base = reference->GetLayer(0)->Id();
    const uint16_t ana_id = ana.client->LocalPeerId();
    assert(WaitUntil([&]() { return ana.Settled(); }));

    ana.client->DebugDropConnection();
    assert(WaitUntil([&]() { return host.SuspendedCount() == 1; }));
    // Com a Ana fora, o Host pinta mais do que a fila dela comporta.
    const std::vector<std::vector<StrokePoint>> host_strokes = {
        MakeStroke(20, 20, 20, 12), MakeStroke(650, 30, -20, 14), MakeStroke(40, 460, 21, -13)};
    for (const auto& points : host_strokes) {
        PaintViaSession(host, base, points, Color32(0, 0, 0, 255));
        PaintDirect(*reference, ref_base, points, Color32(0, 0, 0, 255));
    }
    // E a Ana, fora do ar, também pinta.
    const std::vector<StrokePoint> ana_points = MakeStroke(350, 240, 4, 4);
    PaintViaSession(*ana.client, base, ana_points, Color32(220, 30, 30, 255));
    PaintDirect(*reference, ref_base, ana_points, Color32(220, 30, 30, 255));

    assert(WaitUntil([&]() { return ana.reloads == 1; }));
    assert(WaitUntil([&]() { return ana.Settled(); }));
    assert(WaitUntil([&]() { return SameDocument(host, ana); }));
    assert(ana.client->LocalPeerId() == ana_id && !ana.ended);   // a mesma participante
    assert(Hash(*host.Document()) == Hash(*reference));          // o traço dela entrou, uma vez
    assert(host.SuspendedCount() == 0 && host.Peers().size() == 2);
    host.Leave();
}

// Teste 8: o prazo para voltar venceu. O Host já tratou como saída (as camadas dela passaram ao
// anfitrião); ao reconectar ela entra como participante novo e o que estava na fila se perde.
static void TestExpiredSessionJoinsAsNew() {
    std::cout << "[Teste 8] Prazo vencido: entra como participante novo..." << std::endl;
    constexpr int kShortWindowMs = 150;
    constexpr int kFastHeartbeatMs = 40;
    constexpr int kLateReconnectMs = 700;
    auto doc = MakeDocument();
    CoopHost host;
    HostConfig host_cfg = MakeHostConfig(doc, RoomMode::PerLayer);
    host_cfg.timeouts.resume_window_ms = kShortWindowMs;
    host_cfg.timeouts.ping_interval_ms = kFastHeartbeatMs;
    StartHost(host, host_cfg);
    int peers_left_on_host = 0;
    QObject::connect(&host, &CoopSession::remotePeerLeft, [&](quint16) { ++peers_left_on_host; });
    Guest ana;
    ClientConfig ana_cfg = Guest::Config(host.ServerPort(), "Ana");
    ana_cfg.timeouts.reconnect_base_ms = kLateReconnectMs;
    ana_cfg.timeouts.reconnect_max_ms = kLateReconnectMs;
    ana.Join(ana_cfg);
    const int base = doc->GetLayer(0)->Id();
    const uint16_t old_id = ana.client->LocalPeerId();
    ana.client->RequestAddLayer("Da Ana", base);
    assert(WaitUntil([&]() { return doc->LayerCount() == 2 && ana.Settled(); }));
    const int ana_layer = doc->GetLayer(1)->Id();
    assert(host.OwnerOf(ana_layer) == old_id);
    PaintViaSession(*ana.client, ana_layer, MakeStroke(80, 80, 6, 3), Color32(220, 30, 30, 255));
    assert(WaitUntil([&]() { return ana.Settled() && SameDocument(host, ana); }));
    const uint64_t committed = Hash(*doc);

    ana.client->DebugDropConnection();
    PaintViaSession(*ana.client, ana_layer, MakeStroke(90, 300, 7, -2), Color32(20, 160, 60, 255));
    assert(ana.client->QueuedActions() == 1);
    // O prazo vence antes da primeira tentativa dela: para o Host, ela saiu.
    assert(WaitUntil([&]() { return peers_left_on_host == 1; }));
    assert(host.SuspendedCount() == 0 && host.Peers().size() == 1);
    assert(host.OwnerOf(ana_layer) == CoopHost::kHostPeerId);

    assert(WaitUntil([&]() { return ana.reloads == 1; }));
    assert(WaitUntil([&]() { return ana.Settled(); }));
    assert(!ana.ended && ana.client->LocalPeerId() != old_id);
    assert(ana.client->QueuedActions() == 0);
    assert(WaitUntil([&]() { return SameDocument(host, ana); }));
    assert(Hash(*doc) == committed);   // o traço feito fora do ar não entrou
    // O Host lista a participante só depois de processar o Ready dela (assíncrono ao `Settled`).
    assert(WaitUntil([&]() { return host.Peers().size() == 2; }));
    host.Leave();
}

// Teste 9: fora do ar, a fila do convidado tem teto. Passando dele a sessão encerra avisando.
static void TestGuestQueueOverLimitEndsSession() {
    std::cout << "[Teste 9] Fila do convidado acima do teto: encerra com aviso..." << std::endl;
    constexpr size_t kTinyQueueFrames = 12;
    constexpr int kNeverReconnectMs = 30000;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    Guest ana;
    ClientConfig ana_cfg = Guest::Config(host.ServerPort(), "Ana");
    ana_cfg.resend.max_frames = kTinyQueueFrames;
    ana_cfg.timeouts.reconnect_base_ms = kNeverReconnectMs;
    ana_cfg.timeouts.reconnect_max_ms = kNeverReconnectMs;
    ana.Join(ana_cfg);
    const int base = doc->GetLayer(0)->Id();
    assert(WaitUntil([&]() { return ana.Settled(); }));

    ana.client->DebugDropConnection();
    assert(ana.client->IsReconnecting() && !ana.ended);
    constexpr int kStrokes = 8;   // cada traço são 4 quadros: bem mais que o teto
    for (int i = 0; i < kStrokes; ++i) {
        PaintViaSession(*ana.client, base, MakeStroke(60 + i * 20, 250, 3, 3), Color32(220, 30, 30, 255));
    }
    assert(ana.ended && ana.end_reason.contains("sem conexão"));
    assert(!ana.client->IsReconnecting());
    host.Leave();
}

// Teste 10: números fora da faixa são violação de protocolo; e a volta crua (Resume) funciona,
// inclusive assumindo uma conexão que o Host ainda achava viva.
static void TestOutOfRangeNumbersAndRawResume() {
    std::cout << "[Teste 10] Ack/Resume fora da faixa recusados; volta por conexão nova..." << std::endl;
    constexpr uint64_t kAbsurdCount = 1000000;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    int peers_left_on_host = 0;
    QObject::connect(&host, &CoopSession::remotePeerLeft, [&](quint16) { ++peers_left_on_host; });
    const int base = doc->GetLayer(0)->Id();

    // (a) Ack maior do que o Host enviou: recusado e desconectado, sem ficar à espera de volta.
    {
        RawGuest liar;
        liar.Join(host.ServerPort(), "Mentiroso");
        assert(WaitUntil([&]() { return host.Peers().size() == 2; }));
        liar.Send(MsgType::Ack, Encode(AckMsg{kAbsurdCount}));
        assert(liar.WaitFor(MsgType::Reject));
        assert(DecodeReject(liar.Last(MsgType::Reject)->payload)->reason == RejectReason::ProtocolError);
        assert(WaitUntil([&]() { return liar.Disconnected() && host.ConnectionCount() == 0; }));
        assert(host.SuspendedCount() == 0 && host.Peers().size() == 1);
    }

    // (b) Queda, e a volta dizendo ter recebido mais do que existe: recusada; a sessão continua lá.
    RawGuest first;
    first.Join(host.ServerPort(), "Cru");
    assert(WaitUntil([&]() { return host.Peers().size() == 2; }));
    const uint16_t raw_id = first.PeerId();
    assert(WaitUntil([&]() { return first.Count(MsgType::LayerOwners) == 1; }));
    const uint64_t received_before = first.ReliableReceived();
    first.Cut();
    assert(WaitUntil([&]() { return host.SuspendedCount() == 1; }));
    PaintViaSession(host, base, MakeStroke(80, 250, 6, 3), Color32(0, 0, 0, 255));   // ela perde isto
    {
        RawGuest liar;
        assert(!liar.Resume(host.ServerPort(), "Cru", first.Token(), kAbsurdCount).has_value());
        assert(liar.WaitRejected() == RejectReason::ProtocolError);
        assert(host.SuspendedCount() == 1);
    }

    // O token não substitui a senha, e sem o token certo ninguém assume o lugar dela.
    {
        RawGuest no_password;
        assert(!no_password.Resume(host.ServerPort(), "Cru", first.Token(), received_before, "errada"));
        assert(no_password.WaitRejected() == RejectReason::WrongPassword);
        RawGuest no_token;
        Nonce wrong_token = first.Token();
        wrong_token[0] = static_cast<uint8_t>(wrong_token[0] + 1);
        assert(!no_token.Resume(host.ServerPort(), "Cru", wrong_token, received_before));
        assert(no_token.WaitRejected() == RejectReason::BadNickname);   // o apelido segue ocupado
        assert(host.SuspendedCount() == 1 && host.ConnectionCount() <= 2);
    }

    // (c) Volta certa: o mesmo participante, e chega exatamente o que ela perdeu.
    RawGuest second;
    const auto resumed = second.Resume(host.ServerPort(), "Cru", first.Token(), received_before);
    assert(resumed && !resumed->snapshot && resumed->received == 0);
    assert(second.WaitFor(MsgType::Commit, 1));
    assert(host.SuspendedCount() == 0 && host.ConnectionCount() == 1 && host.Peers().size() == 2);
    assert(peers_left_on_host == 1);   // só o mentiroso de (a) saiu

    // (d) Outra conexão volta com o mesmo token enquanto a anterior ainda está aberta: assume o
    // lugar dela (o convidado percebeu a queda antes do Host) sem ninguém sair da sala.
    const uint64_t received_by_second = received_before + second.ReliableReceived();
    RawGuest third;
    const auto taken = third.Resume(host.ServerPort(), "Cru", first.Token(), received_by_second);
    assert(taken && !taken->snapshot);
    assert(WaitUntil([&]() { return second.Disconnected(); }));
    assert(WaitUntil([&]() { return host.ConnectionCount() == 1; }));
    assert(host.SuspendedCount() == 0 && host.Peers().size() == 2 && peers_left_on_host == 1);
    SendRawStroke(third, 1, base, MakeStroke(300, 300, 5, 2), Color32(220, 30, 30, 255));
    assert(third.WaitFor(MsgType::Commit, 1));          // e segue editando como o mesmo participante
    const auto commit = DecodeCommit(third.Last(MsgType::Commit)->payload);
    assert(commit && commit->author == raw_id);
    host.Leave();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestAcksDrainBothQueues();
    TestCutInTheMiddleOfAStroke();
    TestQueuedActionsReplayInOrder();
    TestCutDuringLayerOperation();
    TestCutDuringSnapshot();
    TestDuplicateDeliveryChangesNothing();
    TestHostHistoryOverflowFallsBackToSnapshot();
    TestExpiredSessionJoinsAsNew();
    TestGuestQueueOverLimitEndsSession();
    TestOutOfRangeNumbersAndRawResume();
    std::cout << "CoopResume: todos os testes passaram." << std::endl;
    return 0;
}
