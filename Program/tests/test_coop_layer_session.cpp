// F14/C3a — estrutura de camadas pela rede (loopback): Host + 2 convidados (ficha 16 §6c).
// Cada um muda a estrutura como a UI faz (no proprio documento, depois Check/Publish), e
// mesclar/duplicar vao como pedido. Criterio: arvore (ordem, pastas, propriedades) e pixels
// IDENTICOS nos tres; recusa desfaz a mudanca de quem errou.

#include "brush/brush_engine.hpp"
#include "event_wait.hpp"
#include "core/canvas/canvas.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 10000;
constexpr char kPassword[] = "tinta";

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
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

uint64_t HashPixels(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        h = (h ^ static_cast<uint64_t>(layer->Id())) * 1099511628211ULL;
        for (int32_t y = 0; y < canvas.Height(); y += 3) {
            for (int32_t x = 0; x < canvas.Width(); x += 3) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                h = (h ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) *
                    1099511628211ULL;
            }
        }
    }
    return h;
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
    Canvas& Doc() { return *client->Document(); }
};

bool Same(CoopHost& host, std::initializer_list<Guest*> guests) {
    const LayerTree tree = CaptureTree(*host.Document());
    const uint64_t pixels = HashPixels(*host.Document());
    for (Guest* g : guests) {
        if (CaptureTree(g->Doc()) != tree || HashPixels(g->Doc()) != pixels) {
            return false;
        }
    }
    return true;
}

// Como a UI do convidado: muda o documento, verifica e publica (ou desfaz, se recusado).
bool GuestEdits(CoopSession& session, const std::function<void(Canvas&)>& op) {
    op(*session.Document());
    if (session.CheckLocalLayerEdits()) {
        session.RevertLocalLayerEdits();
        return false;
    }
    session.PublishLocalLayerEdits();
    return true;
}

int32_t IdOf(const Canvas& c, const std::string& name) {
    for (const LayerNode& n : CaptureTree(c)) {
        if (n.name == name) {
            return n.id;
        }
    }
    return -1;
}

void Paint(Canvas& doc, int32_t layer_id, int x0, int y0, Color32 color) {
    for (int y = y0; y < y0 + 40; ++y) {
        for (int x = x0; x < x0 + 120; ++x) {
            doc.FindLayerById(layer_id)->Grid().SetPixel(x, y, color);
        }
    }
}

// Tiles do retangulo pintado por Paint (para o commit do Host).
OldTiles TilesOf(int x0, int y0) {
    OldTiles tiles;
    for (int ty = y0 / Tile::SIZE; ty <= (y0 + 40) / Tile::SIZE; ++ty) {
        for (int tx = x0 / Tile::SIZE; tx <= (x0 + 120) / Tile::SIZE; ++tx) {
            tiles[SparseGrid::MakeKey(tx, ty)] = nullptr;
        }
    }
    return tiles;
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    auto doc = std::make_shared<Canvas>(500, 400, 300.0);
    doc->GetLayer(0)->SetName("Papel");
    Paint(*doc, doc->GetLayer(0)->Id(), 10, 10, Color32(250, 240, 220, 255));
    LayerPtr folder = doc->AddLayer("Pasta Host", LayerType::Folder);
    LayerPtr ink = doc->AddLayer("Tinta", LayerType::Raster);
    Paint(*doc, ink->Id(), 60, 60, Color32(20, 20, 20, 255));
    CoopHost host;
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = RoomMode::PerLayer;
    cfg.document = doc;
    QString error;
    assert(host.Start(cfg, error));
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");

    std::cout << "[1] Ana cria duas camadas e as agrupa numa pasta propria..." << std::endl;
    ana.client->RequestAddLayer("Ana 1", -1);
    ana.client->RequestAddLayer("Ana 2", -1);
    assert(WaitUntil([&]() { return IdOf(ana.Doc(), "Ana 2") > 0 && Same(host, {&ana, &bia}); }));
    const int32_t ana1 = IdOf(ana.Doc(), "Ana 1");
    const int32_t ana2 = IdOf(ana.Doc(), "Ana 2");
    Paint(*doc, ana1, 200, 200, Color32(200, 30, 30, 255));   // o Host pinta por ela (atalho do teste)
    host.EndLocalStroke(0, ana1, TilesOf(200, 200));
    assert(GuestEdits(*ana.client, [&](Canvas& c) {
        LayerPtr f = c.AddLayer("Pasta Ana", LayerType::Folder);
        c.FindLayerById(ana1)->SetParentFolderId(f->Id());
        c.FindLayerById(ana2)->SetParentFolderId(f->Id());
        c.FindLayerById(ana2)->SetOpacity(0.5f);
    }));
    assert(WaitUntil([&]() { return IdOf(*doc, "Pasta Ana") > 0 && Same(host, {&ana, &bia}); }));
    const int32_t ana_folder = IdOf(*doc, "Pasta Ana");
    assert(host.OwnerOf(ana_folder) == ana.client->LocalPeerId());
    assert(WaitUntil([&]() { return bia.client->OwnerOf(ana_folder) == ana.client->LocalPeerId(); }));
    std::cout << "  pasta da Ana com as duas camadas nos tres; dona = Ana" << std::endl;

    std::cout << "[2] Bia tenta renomear a pasta da Ana: desfeito na hora, sem enviar..." << std::endl;
    assert(!GuestEdits(*bia.client, [&](Canvas& c) { c.FindLayerById(ana_folder)->SetName("Minha"); }));
    assert(IdOf(bia.Doc(), "Pasta Ana") == ana_folder && Same(host, {&ana, &bia}));
    std::cout << "  recusado localmente, nada divergiu" << std::endl;

    std::cout << "[3] Bia cria camada, poe na pasta do anfitriao e muda a mesclagem..." << std::endl;
    bia.client->RequestAddLayer("Bia 1", -1);
    assert(WaitUntil([&]() { return IdOf(bia.Doc(), "Bia 1") > 0 && Same(host, {&ana, &bia}); }));
    const int32_t bia1 = IdOf(bia.Doc(), "Bia 1");
    assert(GuestEdits(*bia.client, [&](Canvas& c) {
        c.FindLayerById(bia1)->SetParentFolderId(folder->Id());
        c.FindLayerById(bia1)->SetBlendMode(BlendMode::Multiply);
    }));
    assert(WaitUntil([&]() { return doc->FindLayerById(bia1)->ParentFolderId() == folder->Id() && Same(host, {&ana, &bia}); }));
    std::cout << "  Bia na pasta do anfitriao, Multiplicar, nos tres" << std::endl;

    std::cout << "[4] Anfitriao reordena e esconde a pasta dele pela propria UI..." << std::endl;
    doc->MoveLayer(static_cast<size_t>(doc->FindLayerIndexById(ink->Id())), 0);
    doc->FindLayerById(folder->Id())->SetVisible(false);
    host.PublishLocalLayerEdits();
    assert(WaitUntil([&]() { return Same(host, {&ana, &bia}); }));
    std::cout << "  ordem e visibilidade iguais nos tres" << std::endl;

    std::cout << "[5] Ana duplica a propria camada pintada e mescla a copia de volta..." << std::endl;
    ana.client->RequestDuplicate(ana1);
    assert(WaitUntil([&]() { return IdOf(ana.Doc(), "Ana 1 (cópia)") > 0 && Same(host, {&ana, &bia}); }));
    const int32_t copy = IdOf(*doc, "Ana 1 (cópia)");
    assert(host.OwnerOf(copy) == ana.client->LocalPeerId());
    assert(doc->FindLayerById(copy)->Grid().GetPixel(210, 210).a == 255);
    std::cout << "  copia com os pixels nos tres; dona = Ana" << std::endl;
    // A copia vira recorte, com tinta fora da base (num ladrilho que a base nem tem): nao pode voltar.
    Paint(*doc, copy, 300, 300, Color32(30, 30, 200, 255));
    host.EndLocalStroke(0, copy, TilesOf(300, 300));
    // E a base, meio transparente, tem tinta num ladrilho que a copia nao tem: todos recebem os dois.
    Paint(*doc, ana1, 10, 300, Color32(30, 160, 30, 255));
    host.EndLocalStroke(0, ana1, TilesOf(10, 300));
    assert(GuestEdits(*ana.client, [&](Canvas& c) {
        c.FindLayerById(copy)->SetClippingGroup(true);
        c.FindLayerById(ana1)->SetOpacity(0.5f);
    }));
    assert(WaitUntil([&]() { return doc->FindLayerById(copy)->IsClippingGroup() && Same(host, {&ana, &bia}); }));
    // Travada, o Host não mescla nem a pedido da dona.
    const int ana_rejections = ana.rejections;
    assert(GuestEdits(*ana.client, [&](Canvas& c) { c.FindLayerById(ana1)->SetLocked(true); }));
    assert(WaitUntil([&]() { return doc->FindLayerById(ana1)->IsLocked() && Same(host, {&ana, &bia}); }));
    ana.client->RequestMergeDown(copy);
    assert(WaitUntil([&]() { return ana.rejections > ana_rejections; }) && IdOf(*doc, "Ana 1 (cópia)") == copy);
    assert(GuestEdits(*ana.client, [&](Canvas& c) { c.FindLayerById(ana1)->SetLocked(false); }));
    assert(WaitUntil([&]() { return !doc->FindLayerById(ana1)->IsLocked() && Same(host, {&ana, &bia}); }));
    ana.client->RequestMergeDown(copy);
    assert(WaitUntil([&]() { return IdOf(*doc, "Ana 1 (cópia)") < 0 && Same(host, {&ana, &bia}); }));
    const Layer* merged = ana.Doc().FindLayerById(ana1);
    assert(merged->Opacity() == 1.0f);   // os 50% foram para os pixels
    assert(merged->Grid().GetPixel(210, 210).a == 128 && merged->Grid().GetPixel(20, 310).a == 128);
    assert(merged->Grid().GetPixel(310, 310).a == 0);
    std::cout << "  mesclada de volta: pixels e arvore iguais nos tres, sem a tinta escondida" << std::endl;
    const int bia_rejections = bia.rejections;
    bia.client->RequestMergeDown(bia1);   // a de baixo nao e dela
    assert(WaitUntil([&]() { return bia.rejections > bia_rejections; }));
    assert(IdOf(*doc, "Bia 1") == bia1 && Same(host, {&ana, &bia}));
    std::cout << "  Bia mesclar na camada de outro: recusado pelo Host" << std::endl;

    std::cout << "[6] Mudancas simultaneas: Ana e Bia mexem ao mesmo tempo; tudo converge..." << std::endl;
    for (int i = 0; i < 10; ++i) {
        GuestEdits(*ana.client, [&](Canvas& c) { c.FindLayerById(ana2)->SetOpacity(0.1f * (i + 1)); });
        GuestEdits(*bia.client, [&](Canvas& c) {
            const int idx = c.FindLayerIndexById(bia1);
            c.MoveLayer(static_cast<size_t>(idx), static_cast<size_t>((idx + 1) % static_cast<int>(c.LayerCount())));
        });
        QCoreApplication::processEvents();
    }
    assert(WaitUntil([&]() { return Same(host, {&ana, &bia}); }));
    std::cout << "  arvores e pixels identicos nos tres" << std::endl;

    host.Leave();
    std::cout << "CoopLayerSession: todos os testes passaram." << std::endl;
    return 0;
}
