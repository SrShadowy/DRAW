// Draw Coop — sonda de conexão lenta. NAO e teste do CTest. Sobe um anfitrião e um convidado no
// mesmo processo, ligados por um "fio lento" (um repasse TCP local que limita a banda e atrasa
// cada sentido), parecido com uma sala pelo relay de uma VPN. O anfitrião despacha uma edição
// pesada (ladrilhos de pintura que quase não compactam) e, enquanto ela trafega, manda o cursor
// dele a cada 100 ms. A sonda mede quanto tempo cada cursor leva para chegar ao convidado, o
// maior "ping" que o anfitrião mostra e quanto tempo a edição leva para terminar.
//
//   coop_slow_link_probe [kbit_por_segundo] [atraso_ms_por_sentido] [ladrilhos]
//   (padrão: 1000 kbit/s, 30 ms, 12 ladrilhos; 0 kbit/s = sem o fio, direto no anfitrião)

#include "../event_wait.hpp"
#include "core/canvas/canvas.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr char kPassword[] = "sonda";
constexpr int kCanvasSize = 2048;
constexpr int kDefaultKbit = 1000;
constexpr int kDefaultDelayMs = 30;
constexpr int kDefaultTiles = 12;
constexpr int kTickMs = 5;
constexpr int kBitsPerByte = 8;
constexpr qint64 kLinkBufferBytes = 16 * 1024;   // o fio não guarda mais que isto por sentido
constexpr int kCursorEveryMs = 100;
constexpr int kJoinTimeoutMs = 120000;
constexpr int kTransferTimeoutMs = 600000;
constexpr uint32_t kNoiseMul = 2654435761u;
constexpr int kNoiseShift = 13;
constexpr size_t kTimelineParts = 10;

// Um sentido do fio: lê da origem só o que a banda permite e entrega ao destino depois do atraso.
struct Pipe {
    QTcpSocket* from = nullptr;
    QTcpSocket* to = nullptr;
    double budget = 0;
    std::deque<std::pair<qint64, QByteArray>> in_flight;   // (quando entrega, bytes)

    void Tick(qint64 now_ms, double bytes_per_tick, int delay_ms) {
        if (!from || !to) {
            return;
        }
        budget = std::min(budget + bytes_per_tick, bytes_per_tick * 2);
        const qint64 take = std::min<qint64>(static_cast<qint64>(budget), from->bytesAvailable());
        if (take > 0) {
            in_flight.emplace_back(now_ms + delay_ms, from->read(take));
            budget -= static_cast<double>(take);
        }
        while (!in_flight.empty() && in_flight.front().first <= now_ms) {
            to->write(in_flight.front().second);
            in_flight.pop_front();
        }
    }
};

// Repasse TCP local com banda e atraso. O convidado conecta aqui; daqui sai a conexão ao anfitrião.
class SlowLink : public QObject {
public:
    SlowLink(uint16_t host_port, int kbit, int delay_ms)
        : bytes_per_tick_(kbit * 1000.0 / kBitsPerByte * kTickMs / 1000.0), delay_ms_(delay_ms) {
        server_.listen(QHostAddress::LocalHost, 0);
        connect(&server_, &QTcpServer::newConnection, this, [this, host_port]() {
            QTcpSocket* guest_side = server_.nextPendingConnection();
            auto* host_side = new QTcpSocket(this);
            Shrink(guest_side);
            connect(host_side, &QTcpSocket::connected, this, [this, host_side]() { Shrink(host_side); });
            host_side->connectToHost(QHostAddress::LocalHost, host_port);
            to_host_ = Pipe{guest_side, host_side};
            to_guest_ = Pipe{host_side, guest_side};
        });
        clock_.start();
        connect(&timer_, &QTimer::timeout, this, [this]() {
            const qint64 now = clock_.elapsed();
            to_host_.Tick(now, bytes_per_tick_, delay_ms_);
            to_guest_.Tick(now, bytes_per_tick_, delay_ms_);
        });
        timer_.setTimerType(Qt::PreciseTimer);
        timer_.start(kTickMs);
    }
    [[nodiscard]] uint16_t Port() const { return server_.serverPort(); }

private:
    // Fio de verdade não tem megabytes de espera: nem o Qt nem o sistema guardam além do pouco.
    static void Shrink(QTcpSocket* socket) {
        socket->setReadBufferSize(kLinkBufferBytes);
        socket->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, static_cast<int>(kLinkBufferBytes));
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    }

    QTcpServer server_;
    QTimer timer_;
    QElapsedTimer clock_;
    Pipe to_host_;
    Pipe to_guest_;
    double bytes_per_tick_;
    int delay_ms_;
};

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms) {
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

Color32 Noise(int x, int y) {
    uint32_t h = (static_cast<uint32_t>(x) * kNoiseMul) ^ (static_cast<uint32_t>(y) * (kNoiseMul >> 1));
    h ^= h >> kNoiseShift;
    h *= kNoiseMul;
    return Color32(static_cast<uint8_t>(h), static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h >> 16), 255);
}

// Pinta `count` ladrilhos de ruído no documento do anfitrião e os despacha como uma edição só.
void HeavyEdit(CoopHost& host, Canvas& doc, int count) {
    Layer& layer = *doc.GetLayer(0);
    const int per_row = kCanvasSize / Tile::SIZE;
    TileList tiles;
    OldTiles old_tiles;
    for (int i = 0; i < count; ++i) {
        const int tx = i % per_row;
        const int ty = i / per_row;
        for (int y = 0; y < Tile::SIZE; ++y) {
            for (int x = 0; x < Tile::SIZE; ++x) {
                layer.Grid().SetPixel(tx * Tile::SIZE + x, ty * Tile::SIZE + y, Noise(tx * Tile::SIZE + x, ty * Tile::SIZE + y));
            }
        }
        tiles.emplace_back(tx, ty);
        old_tiles[SparseGrid::MakeKey(tx, ty)] = nullptr;
    }
    host.SubmitDelta(layer.Id(), tiles, old_tiles, false);
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const int kbit = argc > 1 ? std::atoi(argv[1]) : kDefaultKbit;
    const int delay_ms = argc > 2 ? std::atoi(argv[2]) : kDefaultDelayMs;
    const int tile_count = argc > 3 ? std::atoi(argv[3]) : kDefaultTiles;

    auto doc = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    CoopHost host;
    HostConfig cfg;
    cfg.room_name = "Sonda";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = RoomMode::Free;
    cfg.document = doc;
    QString error;
    if (!host.Start(cfg, error)) {
        std::printf("anfitriao nao abriu: %s\n", error.toUtf8().constData());
        return 1;
    }
    SlowLink link(host.ServerPort(), kbit, delay_ms);

    CoopClient guest;
    bool joined = false;
    QObject::connect(&guest, &CoopClient::joined, [&]() { joined = true; });
    ClientConfig guest_cfg;
    guest_cfg.host = "127.0.0.1";
    guest_cfg.port = kbit > 0 ? link.Port() : host.ServerPort();
    guest_cfg.nick = "Convidado";
    guest_cfg.password = kPassword;
    guest.Connect(guest_cfg);
    if (!WaitUntil([&]() { return joined; }, kJoinTimeoutMs)) {
        std::printf("o convidado nao entrou\n");
        return 1;
    }

    // Cursor numerado: x = índice do envio. O convidado anota o atraso de cada um.
    QElapsedTimer clock;
    clock.start();
    std::vector<qint64> sent_at;
    std::vector<qint64> latencies;
    std::vector<qint64> latency_of;   // por índice de envio (-1 = não chegou)
    QObject::connect(&guest, &CoopSession::remoteCursor, [&](const CursorMsg& cursor) {
        const size_t index = static_cast<size_t>(cursor.x);
        if (index < sent_at.size()) {
            latencies.push_back(clock.elapsed() - sent_at[index]);
            latency_of.resize(sent_at.size(), -1);
            latency_of[index] = latencies.back();
        }
    });
    int max_rtt = -1;
    QObject::connect(&host, &CoopSession::networkLatencyUpdated, [&](int rtt_ms, int) { max_rtt = std::max(max_rtt, rtt_ms); });
    QTimer cursor_timer;
    QObject::connect(&cursor_timer, &QTimer::timeout, [&]() {
        CursorMsg cursor;
        cursor.x = static_cast<double>(sent_at.size());
        sent_at.push_back(clock.elapsed());
        host.SendLocalCursor(cursor);
    });

    size_t tiles_seen = 0;
    QObject::connect(&guest, &CoopSession::tilesChanged, [&](int, const TileList& tiles) { tiles_seen += tiles.size(); });
    cursor_timer.start(kCursorEveryMs);
    const qint64 edit_start = clock.elapsed();
    HeavyEdit(host, *doc, tile_count);
    const size_t edit_bytes = host.CommitCounters().pixel_bytes;
    const bool arrived = WaitUntil([&]() { return tiles_seen >= static_cast<size_t>(tile_count); }, kTransferTimeoutMs);
    const qint64 edit_ms = clock.elapsed() - edit_start;
    cursor_timer.stop();
    (void)WaitUntil([&]() { return latencies.size() >= sent_at.size(); }, kJoinTimeoutMs);

    std::sort(latencies.begin(), latencies.end());
    const qint64 median = latencies.empty() ? -1 : latencies[latencies.size() / 2];
    const qint64 worst = latencies.empty() ? -1 : latencies.back();
    std::printf("fio: %d kbit/s, %d ms por sentido | edicao: %d ladrilhos, %zu B, %s em %lld ms\n", kbit, delay_ms,
                tile_count, edit_bytes, arrived ? "chegou" : "NAO CHEGOU", static_cast<long long>(edit_ms));
    std::printf("cursor do anfitriao durante o envio: %zu de %zu chegaram | atraso mediano %lld ms | pior %lld ms\n",
                latencies.size(), sent_at.size(), static_cast<long long>(median), static_cast<long long>(worst));
    std::printf("maior ping mostrado pelo anfitriao: %d ms\n", max_rtt);
    // O pior atraso em cada décimo do envio, na ordem em que os cursores saíram.
    std::printf("pior atraso por decimo do envio (ms):");
    latency_of.resize(sent_at.size(), -1);
    for (size_t part = 0; part < kTimelineParts; ++part) {
        const size_t begin = sent_at.size() * part / kTimelineParts;
        const size_t end = sent_at.size() * (part + 1) / kTimelineParts;
        qint64 peak = -1;
        for (size_t i = begin; i < end; ++i) {
            peak = std::max(peak, latency_of[i]);
        }
        std::printf(" %lld", static_cast<long long>(peak));
    }
    std::printf("\n");
    host.Leave();
    return arrived ? 0 : 1;
}
