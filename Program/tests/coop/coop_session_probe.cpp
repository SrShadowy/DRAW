// F14 — sonda de sessao REAL entre processos/maquinas (Linux x Windows via LAN/VPN). NAO e teste
// do CTest: dois processos, um em cada maquina, conversando pela rede de verdade.
//
//   anfitriao:  coop_session_probe host [porta]
//   visitante:  coop_session_probe guest <ip-do-anfitriao> [porta]
//
// Pelo servidor de salas (F66; DRAW_ROOM_SERVER troca o servidor), com traços pesados numa folha grande:
//
//   anfitriao:  coop_session_probe host-online      (imprime o convite; a sala não aparece na lista)
//   visitante:  coop_session_probe guest-online <convite>
//
// Aqui o anfitriao mede quanto o laço de eventos dele fica preso: é o que a janela travaria.
//
// O visitante pinta uma matriz de pinceis (como a UI faz: previa local + pontos para a sala) e, a
// cada traco, compara a PREVIA no instante de soltar com o resultado OFICIAL devolvido pelo Host,
// pixel a pixel. "0 px" = o traco nao muda ao soltar. No fim, os dois lados imprimem o hash do
// documento: precisam ser iguais.

#include "brush/brush_default_presets.hpp"
#include "brush/brush_engine.hpp"
#include "../event_wait.hpp"
#include "core/canvas/canvas.hpp"
#include "core/canvas/canvas_snapshot.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "net/coop_room_server.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSysInfo>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr char kPassword[] = "sonda";
constexpr int kJoinTimeoutMs = 60000;
constexpr int kCommitTimeoutMs = 15000;
constexpr int kSettleMs = 150;            // commits atrasados do mesmo traco (tiles em lotes)
constexpr int kHostIdleExitMs = 600000;   // anfitriao desiste sem visitante em 10 min
constexpr int kDocWidth = 900;
constexpr int kDocHeight = 600;
constexpr int kStrokePoints = 90;
constexpr double kTabletIntervalMs = 4.0; // ~250 Hz, como uma mesa digitalizadora
constexpr int kBurstStrokes = 8;
constexpr int kBurstPoints = 60;
constexpr uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(5);
    }
    return true;
}

void Pump(int ms) {
    WaitUntil([]() { return false; }, ms);
}

uint64_t HashCanvas(const Canvas& canvas) {
    uint64_t h = kFnvOffset;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        h = (h ^ static_cast<uint64_t>(layer->Id())) * kFnvPrime;
        std::vector<uint64_t> keys;
        for (const auto& [key, tile] : layer->Grid().Tiles()) {
            keys.push_back(key);
        }
        std::sort(keys.begin(), keys.end());
        for (uint64_t key : keys) {
            const auto* bytes = reinterpret_cast<const uint8_t*>(layer->Grid().Tiles().at(key)->Data());
            h = (h ^ key) * kFnvPrime;
            for (size_t b = 0; b < Tile::BYTE_SIZE; ++b) {
                h = (h ^ bytes[b]) * kFnvPrime;
            }
        }
    }
    return h;
}

struct PixelDiff {
    long long pixels = 0;
    int max_delta = 0;
};

PixelDiff Compare(const Canvas& a, const Canvas& b) {
    PixelDiff diff;
    for (size_t i = 0; i < a.LayerCount() && i < b.LayerCount(); ++i) {
        const SparseGrid& ga = a.GetLayer(i)->Grid();
        const SparseGrid& gb = b.GetLayer(i)->Grid();
        for (int32_t y = 0; y < a.Height(); ++y) {
            for (int32_t x = 0; x < a.Width(); ++x) {
                const Color32 ca = ga.GetPixel(x, y);
                const Color32 cb = gb.GetPixel(x, y);
                const int d = std::max({std::abs(ca.r - cb.r), std::abs(ca.g - cb.g),
                                        std::abs(ca.b - cb.b), std::abs(ca.a - cb.a)});
                if (d > 0) {
                    ++diff.pixels;
                    diff.max_delta = std::max(diff.max_delta, d);
                }
            }
        }
    }
    return diff;
}

// Fundo com conteudo (gradiente + faixa): pinceis que misturam/borram leem o que ja existe.
std::shared_ptr<Canvas> MakeDocument() {
    auto doc = std::make_shared<Canvas>(kDocWidth, kDocHeight, 300.0);
    SparseGrid& grid = doc->ActiveLayer()->Grid();
    for (int y = 0; y < kDocHeight; ++y) {
        for (int x = 0; x < kDocWidth; ++x) {
            const bool band = (y > 200 && y < 320);
            grid.SetPixel(x, y, band ? Color32(30, 90, 200, 255)
                                     : Color32(static_cast<uint8_t>(x * 255 / kDocWidth),
                                               static_cast<uint8_t>(y * 255 / kDocHeight), 120, 255));
        }
    }
    return doc;
}

struct ProbeBrush {
    const char* name;
    BrushPaintMode mode;
    StabilizerLevel stabilizer;
    double size;
};

const std::vector<ProbeBrush> kBrushes = {
    {"caneta sem estabilizador", BrushPaintMode::Color, StabilizerLevel::Off, 14.0},
    {"caneta estabilizador L5", BrushPaintMode::Color, StabilizerLevel::L5, 14.0},
    {"caneta estabilizador S3", BrushPaintMode::Color, StabilizerLevel::S3, 14.0},
    {"pincel (mistura)", BrushPaintMode::Brush, StabilizerLevel::L3, 30.0},
    {"pincel d'agua", BrushPaintMode::WaterColor, StabilizerLevel::L3, 40.0},
    {"marcador", BrushPaintMode::Marker, StabilizerLevel::L3, 24.0},
    {"pincel binario", BrushPaintMode::BinaryPen, StabilizerLevel::Off, 10.0},
    {"borracha", BrushPaintMode::Eraser, StabilizerLevel::L3, 26.0},
    {"desfoque", BrushPaintMode::Blur, StabilizerLevel::L3, 36.0},
    {"dedo (smudge)", BrushPaintMode::Smudge, StabilizerLevel::L5, 40.0},
};

// Traco "de mesa": curva com tremor, pressao variando e carimbo de tempo de 250 Hz.
std::vector<StrokePoint> MakeStroke(int index) {
    std::vector<StrokePoint> pts;
    uint32_t state = 777u + static_cast<uint32_t>(index) * 97u;
    const double x0 = 60.0 + (index % 5) * 160.0;
    const double y0 = 120.0 + (index / 5) * 260.0;
    for (int i = 0; i < kStrokePoints; ++i) {
        state = state * 1664525u + 1013904223u;
        const double jitter = (static_cast<double>(state >> 16) / 65535.0 - 0.5) * 1.5;
        const double t = static_cast<double>(i) / (kStrokePoints - 1);
        const double pressure = 0.25 + 0.7 * (t < 0.5 ? t * 2.0 : (1.0 - t) * 2.0);
        pts.emplace_back(Vec2(x0 + 120.0 * t + jitter, y0 + 90.0 * t * t - 45.0 * t + jitter),
                         pressure, 0.0, 0.0, 1000.0 + i * kTabletIntervalMs);
    }
    return pts;
}

int RunHost(uint16_t port) {
    auto doc = MakeDocument();
    CoopHost host;
    HostConfig cfg;
    cfg.room_name = "Sonda";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::Any;
    cfg.port = port;
    cfg.mode = RoomMode::Free;
    cfg.document = doc;
    QString error;
    if (!host.Start(cfg, error)) {
        std::cerr << "Nao foi possivel abrir a sala: " << error.toStdString() << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "[anfitriao] " << QSysInfo::prettyProductName().toStdString() << " — sala na porta "
              << host.ServerPort() << ", senha '" << kPassword << "'. Aguardando o visitante..." << std::endl;
    bool joined = false;
    bool left = false;
    QObject::connect(&host, &CoopSession::peersChanged, [&]() {
        joined = joined || !host.Peers().empty();
    });
    QObject::connect(&host, &CoopSession::remotePeerLeft, [&](quint16) { left = true; });
    if (!WaitUntil([&]() { return joined; }, kHostIdleExitMs)) {
        std::cerr << "[anfitriao] ninguem entrou." << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "[anfitriao] visitante entrou." << std::endl;
    WaitUntil([&]() { return left; }, kHostIdleExitMs);
    std::printf("[anfitriao] hash final do documento: %016llx\n",
                static_cast<unsigned long long>(HashCanvas(*doc)));
    host.Leave();
    Pump(kSettleMs);
    return EXIT_SUCCESS;
}

// Rajada: tracos seguidos SEM esperar a confirmacao, todos no mesmo tile, no ritmo real de uma mesa.
// Com latencia, o commit do traco anterior chega no meio do seguinte; se ele apagar parte da previa
// em andamento, a previa final difere do oficial ("o traco muda ao soltar").
int RunBurst(CoopClient& client, bool& ended) {
    Canvas& doc = *client.Document();
    const int32_t layer_id = doc.GetLayer(0)->Id();
    int commits = 0;
    const auto conn = QObject::connect(&client, &CoopSession::tilesChanged,
                                       [&](int, const TileList&) { ++commits; });
    BrushParams params;
    params.size = 18.0;
    params.stabilizer = StabilizerLevel::L5;
    for (int s = 0; s < kBurstStrokes; ++s) {
        const Color32 color(static_cast<uint8_t>(30 * s), 60, 200, 255);
        BrushEngine engine;
        engine.SetParams(params);
        engine.SetActiveColor(color);
        engine.SetStabilizerLevel(static_cast<int>(params.stabilizer));
        engine.SetTargetLayerId(layer_id);
        std::vector<StrokePoint> pts;
        for (int i = 0; i < kBurstPoints; ++i) {
            // Mesmo tile (256 px, x 256..511, y 256..511), linhas separadas: inicio sem tinta alheia.
            pts.emplace_back(Vec2(300.0 + 2.0 * i, 270.0 + 28.0 * s + std::sin(i * 0.2) * 6.0),
                             0.9, 0.0, 0.0, 5000.0 + (s * kBurstPoints + i) * kTabletIntervalMs);
        }
        engine.BeginStroke(doc, pts.front());
        const uint32_t ref = client.BeginLocalStroke(layer_id, params, color, pts.front());
        client.TrackLocalStroke(ref, layer_id, &engine.StrokeOldTiles());
        for (size_t i = 1; i < pts.size(); ++i) {
            Pump(static_cast<int>(kTabletIntervalMs));   // ritmo real: commits chegam no meio do traco
            engine.UpdateStroke(doc, pts[i]);
            client.AddLocalPoint(ref, pts[i]);
        }
        engine.EndStroke(doc);
        client.EndLocalStroke(ref, layer_id, engine.StrokeOldTiles());
    }
    const CanvasPtr preview = DeepCopyCanvas(doc);
    const bool all = WaitUntil([&]() { return commits >= kBurstStrokes || ended; }, kCommitTimeoutMs);
    Pump(kSettleMs);
    QObject::disconnect(conn);
    const PixelDiff diff = Compare(*preview, doc);
    std::printf("  rajada de %d tracos sem esperar confirmacao (commits=%d): muda ao soltar: %lld px "
                "(maior diferenca %d)\n", kBurstStrokes, commits, diff.pixels, diff.max_delta);
    return (all && diff.pixels == 0) ? 0 : 1;
}

// `control`: manda ao Host uma cor 1 nivel diferente da previa — prova que a sonda acusa diferenca.
int RunGuest(const QString& address, uint16_t port, bool control) {
    CoopClient client;
    bool joined = false;
    bool ended = false;
    QString reason;
    int commits = 0;
    QObject::connect(&client, &CoopClient::joined, [&]() { joined = true; });
    QObject::connect(&client, &CoopSession::ended, [&](const QString& r) { ended = true; reason = r; });
    QObject::connect(&client, &CoopSession::tilesChanged, [&](int, const TileList&) { ++commits; });
    ClientConfig cfg;
    cfg.host = address;
    cfg.port = port;
    cfg.nick = "Visitante";
    cfg.password = kPassword;
    QElapsedTimer join_timer;
    join_timer.start();
    client.Connect(cfg);
    if (!WaitUntil([&]() { return joined || ended; }, kJoinTimeoutMs) || !joined) {
        std::cerr << "[visitante] nao entrou: " << reason.toStdString() << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "[visitante] " << QSysInfo::prettyProductName().toStdString() << " — entrou em "
              << join_timer.elapsed() << " ms." << std::endl;

    Canvas& doc = *client.Document();
    const int32_t layer_id = doc.GetLayer(0)->Id();
    int changed_strokes = 0;
    for (size_t i = 0; i < kBrushes.size(); ++i) {
        const ProbeBrush& b = kBrushes[i];
        BrushParams params;
        params.mode = b.mode;
        params.size = b.size;
        params.stabilizer = b.stabilizer;
        const Color32 color(200, 40, static_cast<uint8_t>(20 * i), 255);
        const std::vector<StrokePoint> pts = MakeStroke(static_cast<int>(i));

        BrushEngine engine;   // como a UI: previa local no documento da sala
        engine.SetParams(params);
        engine.SetActiveColor(color);
        engine.SetStabilizerLevel(static_cast<int>(b.stabilizer));
        engine.SetTargetLayerId(layer_id);
        engine.BeginStroke(doc, pts.front());
        const Color32 sent = control ? Color32(color.r + 1, color.g, color.b, color.a) : color;
        const uint32_t ref = client.BeginLocalStroke(layer_id, params, sent, pts.front());
        for (size_t p = 1; p < pts.size(); ++p) {
            engine.UpdateStroke(doc, pts[p]);
            client.AddLocalPoint(ref, pts[p]);
        }
        engine.EndStroke(doc);
        const CanvasPtr preview = DeepCopyCanvas(doc);   // o que o visitante ve ao soltar
        const int before = commits;
        QElapsedTimer rtt;
        rtt.start();
        client.EndLocalStroke(ref, layer_id, engine.StrokeOldTiles());
        const bool arrived = WaitUntil([&]() { return commits > before || ended; }, kCommitTimeoutMs);
        const qint64 ms = rtt.elapsed();
        Pump(kSettleMs);
        if (!arrived || ended) {
            std::cerr << "[visitante] o resultado oficial nao chegou (" << b.name << ")." << std::endl;
            return EXIT_FAILURE;
        }
        const PixelDiff diff = Compare(*preview, doc);
        changed_strokes += (diff.pixels > 0) ? 1 : 0;
        std::printf("  %-26s ida e volta %4lld ms   muda ao soltar: %lld px (maior diferenca %d)\n",
                    b.name, static_cast<long long>(ms), diff.pixels, diff.max_delta);
    }
    std::printf("[visitante] tracos que mudaram ao soltar: %d de %zu\n", changed_strokes, kBrushes.size());
    changed_strokes += control ? 0 : RunBurst(client, ended);
    std::printf("[visitante] hash final do documento: %016llx\n",
                static_cast<unsigned long long>(HashCanvas(doc)));
    client.Leave();
    Pump(kSettleMs);
    if (control) {
        std::printf("[visitante] CONTROLE: esperado que tracos com tinta mudem (cor enviada difere).\n");
    }
    return changed_strokes == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

constexpr int kHeavyDocSide = 6000;
constexpr int kHeavyPoints = 24;
constexpr int kTickMs = 1;
constexpr int kNoticeableMs = 50;          // daqui para cima a pessoa sente
constexpr int kHeavyTimeoutMs = 120000;

// Quanto o laço de eventos ficou sem voltar: um relógio de 1 ms que mede o próprio atraso.
struct LoopWatch {
    QTimer timer;
    QElapsedTimer since;
    qint64 worst = 0;
    qint64 blocked = 0;   // soma das paradas que se sentem
    int stalls = 0;

    LoopWatch() {
        timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer, &QTimer::timeout, &timer, [this]() {
            const qint64 gap = since.restart();
            worst = std::max(worst, gap);
            if (gap >= kNoticeableMs) {
                ++stalls;
                blocked += gap;
            }
        });
        since.start();
        timer.start(kTickMs);
    }
    void Report(const char* what) {
        std::printf("  %-28s maior parada %5lld ms   paradas >= %d ms: %3d   somadas %6lld ms\n", what,
                    static_cast<long long>(worst), kNoticeableMs, stalls, static_cast<long long>(blocked));
        std::fflush(stdout);
        worst = 0;
        blocked = 0;
        stalls = 0;
    }
};

struct HeavyBrush {
    const char* name;
    const char* preset;   // id de fábrica
    double size;
};

const std::vector<HeavyBrush> kHeavyBrushes = {
    {"caneta 3000 px", "", 3000.0},
    {"pincel d'agua 2000 px", "builtin_water", 2000.0},
    {"oleo real 1500 px", "builtin_oil_pigment", 1500.0},
};

BrushParams HeavyParams(const HeavyBrush& brush) {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    BrushParams params;
    for (const BrushPreset& preset : presets) {
        if (preset.id == brush.preset) {
            params = preset.params;
        }
    }
    params.size = brush.size;
    return params;
}

int RunOnlineHost() {
    auto doc = std::make_shared<Canvas>(kHeavyDocSide, kHeavyDocSide, 300.0);
    CoopHost host;
    HostConfig cfg;
    cfg.room_name = "Sonda";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.mode = RoomMode::Free;
    cfg.document = doc;
    cfg.room_server = RoomServerUrl();
    cfg.listed = false;
    bool left = false;
    bool ended = false;
    int commits = 0;
    LoopWatch watch;
    QObject::connect(&host, &CoopHost::inviteReady, [&](const QString& id) {
        std::printf("CONVITE %s\n", qPrintable(id));
        std::fflush(stdout);
    });
    QObject::connect(&host, &CoopSession::ended, [&](const QString& reason) {
        ended = true;
        std::cerr << "[anfitriao] fim: " << reason.toStdString() << std::endl;
    });
    QObject::connect(&host, &CoopSession::peersChanged, [&]() { watch.Report("(entrada)"); });
    QObject::connect(&host, &CoopSession::remotePeerLeft, [&](quint16) { left = true; });
    QObject::connect(&host, &CoopSession::remoteStrokeCommitted, [&](quint16, quint32) { ++commits; });
    QString error;
    if (!host.Start(cfg, error)) {
        std::cerr << "Nao foi possivel abrir a sala: " << error.toStdString() << std::endl;
        return EXIT_FAILURE;
    }
    for (const HeavyBrush& brush : kHeavyBrushes) {
        const int before = commits;
        WaitUntil([&]() { return commits > before || left || ended; }, kHeavyTimeoutMs);
        Pump(kSettleMs);
        watch.Report(brush.name);
    }
    WaitUntil([&]() { return left || ended; }, kHeavyTimeoutMs);
    std::printf("[anfitriao] hash final do documento: %016llx\n",
                static_cast<unsigned long long>(HashCanvas(*doc)));
    host.Leave();
    Pump(kSettleMs);
    return left ? EXIT_SUCCESS : EXIT_FAILURE;
}

int RunOnlineGuest(const QString& typed) {
    const auto invite = ParseInvite(typed);
    if (!invite) {
        std::cerr << "convite invalido" << std::endl;
        return EXIT_FAILURE;
    }
    CoopClient client;
    bool joined = false;
    bool ended = false;
    int commits = 0;
    QObject::connect(&client, &CoopClient::joined, [&]() { joined = true; });
    QObject::connect(&client, &CoopSession::ended, [&](const QString& reason) {
        ended = true;
        std::cerr << "[visitante] fim: " << reason.toStdString() << std::endl;
    });
    QObject::connect(&client, &CoopSession::tilesChanged, [&](int, const TileList&) { ++commits; });
    ClientConfig cfg;
    cfg.room_server = invite->server;
    cfg.room_id = invite->room_id;
    cfg.nick = "Visitante";
    cfg.password = kPassword;
    client.Connect(cfg);
    if (!WaitUntil([&]() { return joined || ended; }, kJoinTimeoutMs) || !joined) {
        std::cerr << "[visitante] nao entrou" << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "[visitante] " << QSysInfo::prettyProductName().toStdString() << " entrou" << std::endl;
    Pump(kJoinTimeoutMs / 60);
    Canvas& doc = *client.Document();
    const int32_t layer_id = doc.GetLayer(0)->Id();
    int changed = 0;
    for (size_t b = 0; b < kHeavyBrushes.size(); ++b) {
        const BrushParams params = HeavyParams(kHeavyBrushes[b]);
        const Color32 color(200, 40, static_cast<uint8_t>(60 * b), 255);
        BrushEngine engine;
        engine.SetParams(params);
        engine.SetActiveColor(color);
        engine.SetStabilizerLevel(static_cast<int>(params.stabilizer));
        engine.SetTargetLayerId(layer_id);
        const auto point = [&](int i) {
            const double t = static_cast<double>(i) / (kHeavyPoints - 1);
            return StrokePoint(Vec2(1200 + 3600 * t, 1800 + 1000.0 * b + 300 * std::sin(6 * t)), 0.4 + 0.5 * t, 0.0,
                               0.0, 1000.0 + i * kTabletIntervalMs);
        };
        engine.BeginStroke(doc, point(0));
        const uint32_t ref = client.BeginLocalStroke(layer_id, params, color, point(0));
        client.TrackLocalStroke(ref, layer_id, &engine.StrokeOldTiles());
        QElapsedTimer drawing;
        drawing.start();
        for (int i = 1; i < kHeavyPoints; ++i) {
            engine.UpdateStroke(doc, point(i));
            client.AddLocalPoint(ref, point(i));   // atrasado, trata os eventos da caneta sem respirar
        }
        engine.EndStroke(doc);
        const qint64 drew = drawing.elapsed();
        const CanvasPtr preview = DeepCopyCanvas(doc);
        const int before = commits;
        QElapsedTimer answer;
        answer.start();
        client.EndLocalStroke(ref, layer_id, engine.StrokeOldTiles());
        const bool arrived = WaitUntil([&]() { return commits > before || ended; }, kHeavyTimeoutMs);
        const qint64 waited = answer.elapsed();
        Pump(kJoinTimeoutMs / 60);
        const bool same = arrived && HashCanvas(*preview) == HashCanvas(doc);
        changed += same ? 0 : 1;
        std::printf("  %-28s pintou em %5lld ms   resposta em %5lld ms   %s\n", kHeavyBrushes[b].name,
                    static_cast<long long>(drew), static_cast<long long>(waited),
                    same ? "nao muda ao soltar" : "MUDOU ao soltar");
        std::fflush(stdout);
        if (ended) {
            return EXIT_FAILURE;
        }
    }
    std::printf("[visitante] hash final do documento: %016llx\n",
                static_cast<unsigned long long>(HashCanvas(doc)));
    client.Leave();
    Pump(kJoinTimeoutMs / 60);
    return changed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

void Usage() {
    std::cerr << "uso:\n  coop_session_probe host [porta]\n"
                 "  coop_session_probe guest <ip-do-anfitriao> [porta] [--controle]\n"
                 "  coop_session_probe host-online\n"
                 "  coop_session_probe guest-online <convite>\n"
                 "porta padrao: " << kDefaultPort << std::endl;
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const std::string role = (argc > 1) ? argv[1] : std::string();
    if (role == "--smoke") {
        Usage();
        return EXIT_SUCCESS;
    }
    if (role == "host") {
        return RunHost(argc > 2 ? static_cast<uint16_t>(std::atoi(argv[2])) : kDefaultPort);
    }
    if (role == "guest" && argc > 2) {
        const bool control = std::string(argv[argc - 1]) == "--controle";
        const int port_arg = control ? argc - 1 : argc;
        return RunGuest(QString::fromLocal8Bit(argv[2]),
                        port_arg > 3 ? static_cast<uint16_t>(std::atoi(argv[3])) : kDefaultPort, control);
    }
    if (role == "host-online") {
        return RunOnlineHost();
    }
    if (role == "guest-online" && argc > 2) {
        return RunOnlineGuest(QString::fromLocal8Bit(argv[2]));
    }
    Usage();
    return EXIT_FAILURE;
}
