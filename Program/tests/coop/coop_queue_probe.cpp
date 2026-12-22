// Draw Coop — sonda do que a fila da sala carrega. NAO e teste do CTest. Anfitrião e convidado no
// mesmo processo, ligados pelo fio lento (slow_link.hpp), sobre ladrilhos de ruído (quase não
// compactam, como pintura com textura). Mede os bytes que o anfitrião manda ao convidado e quanto
// tempo leva até os dois documentos ficarem iguais e a fila esvaziar, em quatro cenas:
//
//   traços     o convidado faz vários traços de caneta (o que volta para quem pintou)
//   colar      o convidado muda ladrilhos inteiros de uma vez, como colar uma imagem
//   desfazer   o anfitrião desfaz vários traços seguidos, sem esperar
//   refazer a folha   o anfitrião muda a mesma folha várias vezes seguidas (só a última vale)
//
//   coop_queue_probe [kbit_por_segundo] [atraso_ms_por_sentido]   (padrão: 1000 kbit/s, 30 ms)

#include "../canvas_pixel_hash.hpp"
#include "../event_wait.hpp"
#include "brush/brush_engine.hpp"
#include "core/canvas/canvas.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "slow_link.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr char kPassword[] = "sonda";
constexpr int kCanvasSize = 512;   // 2 x 2 ladrilhos
constexpr int kDefaultKbit = 1000;
constexpr int kDefaultDelayMs = 30;
constexpr int kTimeoutMs = 300000;
constexpr int kQuietMs = 400;      // sem bytes novos por este tempo = a fila esvaziou
constexpr int kStrokes = 8;
constexpr int kRepaints = 6;
constexpr int kStrokePoints = 30;
constexpr uint32_t kNoiseMul = 2654435761u;
constexpr int kNoiseShift = 13;

bool WaitUntil(const std::function<bool()>& condition) {
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        if (t.elapsed() > kTimeoutMs) {
            return false;
        }
        DrawTest::PumpEventsFor(2);
    }
    return true;
}

Color32 Noise(int x, int y, uint32_t seed) {
    uint32_t h = (static_cast<uint32_t>(x) * kNoiseMul) ^ (static_cast<uint32_t>(y) * (kNoiseMul >> 1)) ^ seed;
    h ^= h >> kNoiseShift;
    h *= kNoiseMul;
    return Color32(static_cast<uint8_t>(h), static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h >> 16), 255);
}

void FillNoise(Layer& layer, uint32_t seed) {
    for (int y = 0; y < kCanvasSize; ++y) {
        for (int x = 0; x < kCanvasSize; ++x) {
            layer.Grid().SetPixel(x, y, Noise(x, y, seed));
        }
    }
}

// Um traço de caneta como a tela o manda: prévia no documento da sessão e os mesmos pontos.
void PenStroke(CoopSession& session, int32_t layer_id, int index) {
    BrushParams pen;
    pen.size = 12;
    pen.hardness = 0.8;
    pen.spacing = 0.1;
    pen.stabilizer = StabilizerLevel::Off;
    Canvas& doc = *session.Document();
    BrushEngine engine;
    engine.SetParams(pen);
    engine.SetActiveColor(Color32(20, 20, 20, 255));
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(layer_id);
    const auto point = [index](int i) {
        return StrokePoint(Vec2(40 + i * 14, 60 + index * 45 + i * 2), 0.8, 0.0, 0.0, i * 16.0);
    };
    engine.BeginStroke(doc, point(0));
    const uint32_t ref = session.BeginLocalStroke(layer_id, pen, Color32(20, 20, 20, 255), point(0));
    session.TrackLocalStroke(ref, layer_id, &engine.StrokeOldTiles());
    for (int i = 1; i < kStrokePoints; ++i) {
        engine.UpdateStroke(doc, point(i));
        session.AddLocalPoint(ref, point(i));
    }
    engine.EndStroke(doc);
    session.EndLocalStroke(ref, layer_id, engine.StrokeOldTiles());
}

void PasteWholeSheet(CoopSession& session, int32_t layer_id, uint32_t seed) {
    Layer& layer = *session.Document()->FindLayerById(layer_id);
    TileList tiles;
    OldTiles old_tiles;
    for (const auto& [key, tile] : layer.Grid().Tiles()) {
        tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        old_tiles[key] = std::make_shared<Tile>(*tile);
    }
    FillNoise(layer, seed);
    session.SubmitDelta(layer_id, tiles, old_tiles, false);
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const bool smoke = argc > 1 && std::strcmp(argv[1], "--smoke") == 0;
    const int kbit = argc > 1 && !smoke ? std::atoi(argv[1]) : kDefaultKbit;
    const int delay_ms = argc > 2 && !smoke ? std::atoi(argv[2]) : kDefaultDelayMs;

    auto doc = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    FillNoise(*doc->GetLayer(0), 1);
    const int32_t layer_id = doc->GetLayer(0)->Id();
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
    DrawTest::SlowLink link(host.ServerPort(), kbit, delay_ms);
    CoopClient guest;
    bool joined = false;
    QObject::connect(&guest, &CoopClient::joined, [&]() { joined = true; });
    ClientConfig guest_cfg;
    guest_cfg.host = "127.0.0.1";
    guest_cfg.port = smoke ? host.ServerPort() : link.Port();
    guest_cfg.nick = "Convidado";
    guest_cfg.password = kPassword;
    guest.Connect(guest_cfg);
    if (!WaitUntil([&]() { return joined; })) {
        std::printf("o convidado nao entrou\n");
        return 1;
    }
    if (smoke) {
        PenStroke(guest, layer_id, 0);
        bool same = false;
        QElapsedTimer timer;
        timer.start();
        while (!same && timer.elapsed() < 10000) {
            DrawTest::PumpEventsFor(2);
            same = TestHash::HashCanvasPixels(*doc) == TestHash::HashCanvasPixels(*guest.Document());
        }
        host.Leave();
        std::printf("coop_queue_probe smoke: %s\n", same ? "documentos iguais" : "DIVERGIU");
        return same ? 0 : 1;
    }

    // Espera o fio ficar quieto e devolve quando o último byte passou.
    QElapsedTimer clock;
    clock.start();
    const auto settle = [&]() {
        qint64 seen = link.BytesToGuest() + link.BytesToHost();
        qint64 last_change = clock.elapsed();
        (void)WaitUntil([&]() {
            const qint64 now = link.BytesToGuest() + link.BytesToHost();
            if (now != seen) {
                seen = now;
                last_change = clock.elapsed();
            }
            return clock.elapsed() - last_change > kQuietMs;
        });
        return last_change;
    };
    const auto scene = [&](const char* name, const std::function<void()>& act) {
        (void)settle();
        const qint64 down = link.BytesToGuest();
        const qint64 start = clock.elapsed();
        act();
        const qint64 end = settle();
        const bool same = TestHash::HashCanvasPixels(*doc) == TestHash::HashCanvasPixels(*guest.Document());
        std::printf("%-34s anfitriao -> convidado %9lld B | pronto em %6lld ms | %s\n", name,
                    static_cast<long long>(link.BytesToGuest() - down), static_cast<long long>(end - start),
                    same ? "documentos iguais" : "DIVERGIU");
    };

    std::printf("fio: %d kbit/s, %d ms por sentido\n", kbit, delay_ms);
    scene("convidado: 8 tracos de caneta", [&]() {
        for (int i = 0; i < kStrokes; ++i) {
            PenStroke(guest, layer_id, i);
        }
    });
    scene("convidado: cola 4 ladrilhos", [&]() { PasteWholeSheet(guest, layer_id, 2); });
    scene("anfitriao: 8 tracos de caneta", [&]() {
        for (int i = 0; i < kStrokes; ++i) {
            PenStroke(host, layer_id, i);
        }
    });
    scene("anfitriao: 1 desfazer", [&]() { host.RequestUndo(); });
    scene("anfitriao: 7 desfazeres seguidos", [&]() {
        for (int i = 1; i < kStrokes; ++i) {
            host.RequestUndo();
        }
    });
    const size_t encoded = host.CommitCounters().pixel_bytes;
    scene("anfitriao: folha refeita 6 vezes", [&]() {
        for (int i = 0; i < kRepaints; ++i) {
            PasteWholeSheet(host, layer_id, 10 + static_cast<uint32_t>(i));
        }
    });
    const CoopHost::CommitTileCounters counters = host.CommitCounters();
    std::printf("  sem limpar a fila iriam %zu B de ladrilhos; %zu ladrilhos sairam da fila\n",
                counters.pixel_bytes - encoded, counters.superseded_tiles);
    host.Leave();
    return 0;
}
