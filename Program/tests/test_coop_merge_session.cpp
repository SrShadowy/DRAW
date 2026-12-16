// F52 — "Mesclar visíveis" e "Achatar imagem" numa sala do Draw Coop: o Host faz a operação no
// documento oficial e todos terminam com o mesmo documento que a operação local daria; quem não pode
// editar todas as camadas que sairiam recebe a recusa e nada muda.

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "render/layer_merge.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 12000;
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

// Ids, nomes, visibilidade e pixels de cada camada, na ordem da pilha.
uint64_t HashCanvas(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    const auto mix = [&h](uint64_t v) { h = (h ^ v) * 1099511628211ULL; };
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        mix(static_cast<uint64_t>(layer->Id()));
        mix(layer->IsVisible() ? 1 : 0);
        for (const char c : layer->Name()) {
            mix(static_cast<uint8_t>(c));
        }
        for (int32_t y = 0; y < canvas.Height(); y += 2) {
            for (int32_t x = 0; x < canvas.Width(); x += 2) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                mix((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a);
            }
        }
    }
    return h;
}

// Três camadas pintadas (a do meio oculta), com Multiplicar e meia opacidade na de cima.
std::shared_ptr<Canvas> MakeDoc() {
    auto doc = std::make_shared<Canvas>(300, 200, 300.0);
    doc->AddLayer("Meio", LayerType::Raster);
    doc->AddLayer("Topo", LayerType::Raster);
    const Color32 colors[] = {Color32(200, 40, 40, 255), Color32(40, 200, 40, 255), Color32(40, 40, 200, 255)};
    for (size_t i = 0; i < doc->LayerCount(); ++i) {
        Layer* layer = doc->GetLayer(i);
        const int offset = static_cast<int>(i) * 30;
        for (int y = 20 + offset; y < 90 + offset; ++y) {
            for (int x = 20 + offset; x < 120 + offset; ++x) {
                layer->Grid().SetPixel(x, y, colors[i]);
            }
        }
    }
    doc->GetLayer(1)->SetVisible(false);
    doc->GetLayer(2)->SetBlendMode(BlendMode::Multiply);
    doc->GetLayer(2)->SetOpacity(0.5f);
    return doc;
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    int rejections = 0;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::editRejected, [this](const QString&) { ++rejections; });
    }
    void Join(uint16_t port, const std::string& nick) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        client->Connect(cfg);
        assert(WaitUntil([this]() { return joined; }));
    }
};

struct Room {
    std::shared_ptr<Canvas> doc = MakeDoc();
    CoopHost host;
    Guest ana;
    explicit Room(RoomMode mode) {
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = mode;
        cfg.document = doc;
        QString error;
        assert(host.Start(cfg, error));
        ana.Join(host.ServerPort(), "Ana");
    }
    bool Same() const { return HashCanvas(*ana.client->Document()) == HashCanvas(*doc); }
};

// O que a operação local daria no mesmo documento.
uint64_t Expected(MergeScope scope) {
    auto local = MakeDoc();
    assert(MergeLayers(*local, nullptr, scope));
    return HashCanvas(*local);
}

void TestGuestMergesVisible() {
    std::cout << "[mesclar] Convidado pede Mesclar visiveis: todos com o resultado local\n";
    Room room(RoomMode::Free);
    const uint64_t expected = Expected(MergeScope::Visible);
    room.ana.client->RequestMergeShown(false);
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) == expected && room.Same(); }));
    assert(room.doc->LayerCount() == 2);   // a oculta fica, as duas à mostra viram uma
    const Layer* merged = room.doc->GetLayer(1);
    assert(room.host.OwnerOf(merged->Id()) == room.ana.client->LocalPeerId());
    room.host.Leave();
}

void TestHostFlattens() {
    std::cout << "[achatar] Anfitriao achata: sobra uma camada, igual nos dois\n";
    Room room(RoomMode::Free);
    const uint64_t expected = Expected(MergeScope::Flatten);
    room.host.RequestMergeShown(true);
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) == expected && room.Same(); }));
    assert(room.doc->LayerCount() == 1);
    room.host.Leave();
}

void TestOthersLayersRefuse() {
    std::cout << "[recusa] Camadas do anfitriao numa sala por camada: o convidado nao mescla\n";
    Room room(RoomMode::PerLayer);
    const uint64_t before = HashCanvas(*room.doc);
    room.ana.client->RequestMergeShown(true);
    assert(WaitUntil([&]() { return room.ana.rejections > 0; }));
    assert(HashCanvas(*room.doc) == before && room.Same());
    room.host.Leave();
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestGuestMergesVisible();
    TestHostFlattens();
    TestOthersLayersRefuse();
    std::cout << "CoopMergeSession: todos os testes passaram." << std::endl;
    return 0;
}
