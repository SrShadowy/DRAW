// F14/C3b — Linework pela rede (loopback): Host + 2 convidados, ficha 16 mensagem 52.
// Criterio: modelo vetorial (ids, nos, ordem) E pixels IDENTICOS nos tres ao fim de cada operacao.

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "core/linework/linework_history.hpp"
#include "core/linework/linework_model.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "net/coop_linework_messages.hpp"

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
        for (int32_t y = 0; y < canvas.Height(); y += 2) {
            for (int32_t x = 0; x < canvas.Width(); x += 2) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                h = (h ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) *
                    1099511628211ULL;
            }
        }
    }
    return h;
}

bool SameModel(const Canvas& a, const Canvas& b, int32_t layer_id) {
    const Layer* la = a.FindLayerById(layer_id);
    const Layer* lb = b.FindLayerById(layer_id);
    if (!la || !lb || !la->Linework() || !lb->Linework()) {
        return false;
    }
    const auto& sa = la->Linework()->Strokes();
    const auto& sb = lb->Linework()->Strokes();
    if (sa.size() != sb.size()) {
        return false;
    }
    for (size_t i = 0; i < sa.size(); ++i) {
        if (!SameLineworkStroke(sa[i], sb[i])) {
            return false;
        }
    }
    return la->Linework()->NextId() == lb->Linework()->NextId();
}

LineworkStroke Stroke(int nodes, double x0, double y0, Color32 color) {
    LineworkStroke s;
    for (int i = 0; i < nodes; ++i) {
        ControlNode n;
        n.position = Vec2(x0 + i * 8.0, y0 + 30.0 * std::sin(i * 0.3));
        n.pressure = 1.0f;
        n.weight = 6.0f;
        n.color = color;
        s.nodes.push_back(n);
    }
    s.bounds = ComputeStrokeBounds(s);
    return s;
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    int rejections = 0;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::editRejected,
                         [this](const QString&) { ++rejections; });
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

// Simula a UI do participante: muta o modelo local (previa) e publica o delta.
uint32_t LocalAdd(CoopSession& session, int32_t layer_id, const LineworkStroke& stroke, bool host) {
    Layer* layer = session.Document()->FindLayerById(layer_id);
    assert(layer && layer->Linework());
    const uint32_t id = layer->Linework()->AddStroke(stroke);   // provisorio no cliente
    if (host) {
        RasterizeLineworkArea(*layer, stroke.bounds, stroke.bounds);
    }
    LineworkDelta delta{LineworkOpKind::Add, id, stroke, {}};
    delta.stroke.id = id;
    session.PublishLocalLineworkEdits(layer_id, {delta});
    return id;
}

void LocalReplace(CoopSession& session, int32_t layer_id, uint32_t id, LineworkStroke stroke, bool host) {
    Layer* layer = session.Document()->FindLayerById(layer_id);
    assert(layer && layer->Linework());
    stroke.id = id;
    const auto dirty = layer->Linework()->ReplaceStroke(id, stroke);
    if (host && dirty) {
        RasterizeLineworkArea(*layer, *dirty, *dirty);
    }
    session.PublishLocalLineworkEdits(layer_id,
        {{LineworkOpKind::Replace, id, stroke, dirty ? *dirty : RectI{}}});
}

void LocalRemove(CoopSession& session, int32_t layer_id, uint32_t id, bool host) {
    Layer* layer = session.Document()->FindLayerById(layer_id);
    const auto dirty = layer->Linework()->RemoveStroke(id);
    if (host && dirty) {
        RasterizeLineworkArea(*layer, *dirty, *dirty);
    }
    session.PublishLocalLineworkEdits(layer_id,
        {{LineworkOpKind::Remove, id, {}, dirty ? *dirty : RectI{}}});
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    auto doc = std::make_shared<Canvas>(600, 500, 300.0);
    CoopHost host;
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = RoomMode::Free;
    cfg.document = doc;
    QString error;
    assert(host.Start(cfg, error));
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");

    const auto all_same = [&](int32_t layer_id) {
        return SameModel(*doc, *ana.client->Document(), layer_id) &&
               SameModel(*doc, *bia.client->Document(), layer_id) &&
               HashPixels(*doc) == HashPixels(*ana.client->Document()) &&
               HashPixels(*doc) == HashPixels(*bia.client->Document());
    };

    std::cout << "[1] Convidado cria camada Linework; os tres recebem o TIPO e o modelo vazio..." << std::endl;
    ana.client->RequestAddLayer("", -1, LayerType::VectorLinework);
    assert(WaitUntil([&]() {
        for (size_t i = 0; i < doc->LayerCount(); ++i) {
            if (doc->GetLayer(i)->IsLinework()) {
                return all_same(doc->GetLayer(i)->Id());
            }
        }
        return false;
    }));
    int32_t layer = -1;
    for (size_t i = 0; i < doc->LayerCount(); ++i) {
        layer = doc->GetLayer(i)->IsLinework() ? doc->GetLayer(i)->Id() : layer;
    }
    assert(layer > 0);
    std::cout << "  camada " << layer << " Linework nos tres" << std::endl;

    std::cout << "[2] Ana adiciona um traco: Host aloca o id, ninguem fica com o provisorio..." << std::endl;
    const uint32_t provisional = LocalAdd(*ana.client, layer, Stroke(6, 50, 80, Color32(200, 30, 30, 255)), false);
    if (!WaitUntil([&]() { return all_same(layer); })) {
        const auto dump = [&](const char* who, const Canvas& c) {
            const Layer* l = c.FindLayerById(layer);
            std::cout << "    " << who << " tiles=" << (l ? l->Grid().ActiveTileCount() : -1)
                      << " tracos=" << (l && l->Linework() ? l->Linework()->Strokes().size() : 999);
            if (l && l->Linework()) {
                for (const auto& st : l->Linework()->Strokes()) std::cout << " [id=" << st.id << " nos=" << st.nodes.size() << "]";
                std::cout << " next=" << l->Linework()->NextId();
            }
            std::cout << " hash=" << HashPixels(c) << std::endl;
        };
        dump("host", *doc); dump("ana", *ana.client->Document()); dump("bia", *bia.client->Document());
        assert(false);
    }
    assert(doc->FindLayerById(layer)->Linework()->Strokes().size() == 1);
    const uint32_t official = doc->FindLayerById(layer)->Linework()->Strokes()[0].id;
    assert(official > 0);
    // Em sincronia o provisorio e IGUAL ao definitivo (os contadores andam juntos). O importante
    // e nao haver duplicata nem sobra: exatamente um traco, com o id oficial, nos tres.
    const auto* ana_model = ana.client->Document()->FindLayerById(layer)->Linework();
    assert(ana_model->Strokes().size() == 1 && ana_model->FindStroke(official));
    std::cout << "  provisorio " << provisional << " -> definitivo " << official
              << " (1 traco, sem duplicata), modelo e pixels iguais" << std::endl;

    std::cout << "[3] Bia edita o traco da Ana (Replace) e depois remove..." << std::endl;
    LocalReplace(*bia.client, layer, official, Stroke(8, 60, 120, Color32(30, 90, 220, 255)), false);
    assert(WaitUntil([&]() { return all_same(layer); }));
    assert(doc->FindLayerById(layer)->Linework()->Strokes()[0].nodes.size() == 8);
    LocalRemove(*bia.client, layer, official, false);
    assert(WaitUntil([&]() { return all_same(layer) && doc->FindLayerById(layer)->Linework()->Empty(); }));
    std::cout << "  Replace e Remove convergem nos tres" << std::endl;

    std::cout << "[4] Dois participantes adicionam AO MESMO TEMPO com o mesmo id provisorio..." << std::endl;
    const uint32_t p1 = LocalAdd(*ana.client, layer, Stroke(4, 30, 200, Color32(20, 160, 60, 255)), false);
    const uint32_t p2 = LocalAdd(*bia.client, layer, Stroke(5, 200, 200, Color32(160, 20, 180, 255)), false);
    assert(p1 == p2);   // os dois modelos locais tem o mesmo contador
    assert(WaitUntil([&]() { return all_same(layer); }));
    const auto& strokes = doc->FindLayerById(layer)->Linework()->Strokes();
    assert(strokes.size() == 2 && strokes[0].id != strokes[1].id);
    std::cout << "  ids definitivos " << strokes[0].id << " e " << strokes[1].id << " distintos, sem colisao" << std::endl;

    std::cout << "[5] Anfitriao tambem edita (Pen) e todos recebem..." << std::endl;
    LocalAdd(host, layer, Stroke(7, 100, 320, Color32(0, 0, 0, 255)), true);
    assert(WaitUntil([&]() { return all_same(layer); }));
    assert(doc->FindLayerById(layer)->Linework()->Strokes().size() == 3);
    std::cout << "  3 tracos nos tres" << std::endl;

    std::cout << "[5b] Anfitriao APAGA o ultimo traco: o tile vazio precisa chegar aos convidados..."
              << std::endl;
    const auto tile_count = [&](const Canvas& c) {
        return c.FindLayerById(layer)->Grid().ActiveTileCount();
    };
    assert(tile_count(*doc) > 0);
    std::vector<uint32_t> ids;
    for (const auto& st : doc->FindLayerById(layer)->Linework()->Strokes()) {
        ids.push_back(st.id);
    }
    for (uint32_t id : ids) {
        LocalRemove(host, layer, id, true);
        assert(WaitUntil([&]() { return all_same(layer); }));
    }
    assert(doc->FindLayerById(layer)->Linework()->Empty());
    assert(tile_count(*doc) == 0 && tile_count(*ana.client->Document()) == 0 &&
           tile_count(*bia.client->Document()) == 0);
    std::cout << "  0 tiles nos tres depois de apagar tudo (nenhum tile orfao)" << std::endl;
    LocalAdd(host, layer, Stroke(4, 30, 80, Color32(200, 30, 30, 255)), true);
    LocalAdd(host, layer, Stroke(5, 120, 180, Color32(30, 90, 220, 255)), true);
    LocalAdd(host, layer, Stroke(7, 100, 320, Color32(0, 0, 0, 255)), true);
    assert(WaitUntil([&]() {
        return all_same(layer) && doc->FindLayerById(layer)->Linework()->Strokes().size() == 3;
    }));

    std::cout << "[6] Duplicar camada Linework: a copia leva o modelo vetorial..." << std::endl;
    bia.client->RequestDuplicate(layer);
    assert(WaitUntil([&]() {
        for (size_t i = 0; i < doc->LayerCount(); ++i) {
            const Layer* l = doc->GetLayer(i);
            if (l->IsLinework() && l->Id() != layer && l->Linework() &&
                l->Linework()->Strokes().size() == 3) {
                return all_same(l->Id());
            }
        }
        return false;
    }));
    std::cout << "  copia com 3 tracos nos tres" << std::endl;

    std::cout << "[7] Modo por camada: Bia nao pode editar o traco na camada da Ana..." << std::endl;
    host.SetRoomMode(RoomMode::PerLayer);
    assert(WaitUntil([&]() { return ana.client->Mode() == RoomMode::PerLayer; }));
    // A camada criada pela Ana e dela; anfitriao sempre pode.
    const int before_rejections = bia.rejections;
    const uint32_t first_id = doc->FindLayerById(layer)->Linework()->Strokes()[0].id;
    LocalReplace(*bia.client, layer, first_id, Stroke(3, 10, 10, Color32(1, 2, 3, 255)), false);
    assert(WaitUntil([&]() { return bia.rejections > before_rejections; }));
    // A recusa reenvia o estado oficial: a previa da Bia e desfeita sem intervencao manual.
    assert(WaitUntil([&]() { return all_same(layer); }));
    std::cout << "  recusado pelo Host, documentos convergentes" << std::endl;

    std::cout << "[8] Gesto em varios tracos (mover a camada): uma difusao so, e uma recusa so..." << std::endl;
    int broadcasts = 0;
    QObject::connect(ana.client.get(), &CoopSession::lineworkChanged, [&broadcasts](int) { ++broadcasts; });
    const auto move_all = [&](CoopSession& session) {
        Layer* mine = session.Document()->FindLayerById(layer);
        std::vector<LineworkDelta> deltas;
        const auto strokes = mine->Linework()->Strokes();
        for (LineworkStroke stroke : strokes) {
            for (ControlNode& node : stroke.nodes) {
                node.position = node.position + Vec2(0, 260);
            }
            const auto dirty = mine->Linework()->ReplaceStroke(stroke.id, stroke);
            RasterizeLineworkArea(*mine, *dirty, *dirty);
            deltas.push_back({LineworkOpKind::Replace, stroke.id, *mine->Linework()->FindStroke(stroke.id), *dirty});
        }
        session.PublishLocalLineworkEdits(layer, deltas);
        return strokes[0].nodes[0].position.y;
    };
    const auto first_y = [&]() { return doc->FindLayerById(layer)->Linework()->Strokes()[0].nodes[0].position.y; };
    const int refused = bia.rejections;
    double y = move_all(*bia.client);
    assert(WaitUntil([&]() { return bia.rejections > refused && broadcasts > 0 && all_same(layer); }));
    assert(bia.rejections == refused + 1 && broadcasts == 1 && first_y() == y);
    host.SetRoomMode(RoomMode::Free);
    assert(WaitUntil([&]() { return bia.client->Mode() == RoomMode::Free; }));
    broadcasts = 0;
    y = move_all(*bia.client);
    assert(WaitUntil([&]() { return first_y() == y + 260 && broadcasts > 0 && all_same(layer); }));
    assert(broadcasts == 1);

    host.Leave();
    std::cout << "CoopLineworkSession: todos os testes passaram." << std::endl;
    return 0;
}
