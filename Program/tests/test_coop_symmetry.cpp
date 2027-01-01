// F41f — simetria do traço numa sala do Draw Coop, com anfitrião e convidado de verdade (TCP em
// 127.0.0.1). O traço vai para a sala levando as cópias da simetria; o anfitrião refaz o original e
// cada cópia na mesma ordem de quem pintou. Aqui: os dois lados chegam aos pixels do mesmo gesto
// feito sem rede, um desfazer na sala tira o gesto inteiro (mesmo quando as cópias se cruzam sobre
// tinta que já estava lá), o gesto do anfitrião chega ao convidado, a ordem das cópias é a mesma
// nos dois lados (com o dedo, que muda com a ordem), e cópias inválidas são recusadas na leitura
// da mensagem.

#include "brush/brush_engine.hpp"
#include "brush/stroke_copy.hpp"
#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_edit_messages.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 12000;
constexpr char kPassword[] = "tinta";
constexpr int kWidth = 600;
constexpr int kHeight = 500;
constexpr int kBlockX0 = 240;
constexpr int kBlockY0 = 200;
constexpr int kBlockX1 = 360;
constexpr int kBlockY1 = 300;
constexpr int kRadialCount = 6;
constexpr int kStrokePoints = 40;
constexpr double kStrokeStepMs = 16;
const Vec2 kCenter(300, 250);
const Color32 kInk(30, 90, 200, 255);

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

uint64_t Hash(const Canvas& canvas) {
    return TestHash::HashCanvasPixels(canvas);
}

// Uma camada com um bloco de tinta no meio da folha, debaixo de onde as cópias se cruzam: o
// desfazer precisa devolver exatamente esse bloco.
std::shared_ptr<Canvas> BuildDocument() {
    auto doc = std::make_shared<Canvas>(kWidth, kHeight, 300.0);
    Layer& layer = *doc->GetLayer(0);
    for (int y = kBlockY0; y < kBlockY1; ++y) {
        for (int x = kBlockX0; x < kBlockX1; ++x) {
            layer.Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y), 120, 200));
        }
    }
    return doc;
}

// Pincel que mistura com o que está embaixo, com estabilizador.
BrushParams Brush() {
    BrushParams p;
    p.mode = BrushPaintMode::Brush;
    p.size = 26;
    p.hardness = 0.6;
    p.density = 0.7;
    p.color_blending = 0.6;
    p.spacing = 0.1;
    p.stabilizer = StabilizerLevel::S3;
    return p;
}

// Dedo: cada carimbo arrasta o que encontra, então o resultado muda com a ordem em que o original
// e as cópias pintam. É o caso que prova que os dois lados seguem a mesma ordem.
BrushParams Finger() {
    BrushParams p;
    p.mode = BrushPaintMode::Smudge;
    p.size = 30;
    p.hardness = 0.5;
    p.spacing = 0.08;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

// Giros de um radial de `count` traços (as cópias além do original), com seno e cosseno comuns.
StrokeCopies Radial(int count) {
    StrokeCopies copies;
    copies.center = kCenter;
    for (int step = 1; step < count; ++step) {
        const double angle = 2 * kPi * step / count;
        copies.copies.push_back(StrokeCopy{std::cos(angle), -std::sin(angle), std::sin(angle), std::cos(angle), false, angle});
    }
    return copies;
}

// Traço curvo que passa perto do centro: as cópias se cruzam e pisam no bloco.
std::vector<StrokePoint> Path() {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < kStrokePoints; ++i) {
        const double t = static_cast<double>(i) / (kStrokePoints - 1);
        const Vec2 pos(kCenter.x - 150 + 170 * t, kCenter.y - 20 + 60 * std::sin(t * kPi));
        pts.emplace_back(pos, 0.4 + 0.5 * t, 0.0, 0.0, i * kStrokeStepMs);
    }
    return pts;
}

// O que a tela faz com a simetria ligada (CanvasSymmetryHandler): um motor para o original e um por
// cópia, cada ponto primeiro no original e depois em cada cópia, e os retratos dos ladrilhos de
// antes do gesto colhidos nessa ordem (fica o primeiro).
struct MirroredPainter {
    Canvas& doc;
    StrokeCopies copies;
    BrushEngine main;
    std::vector<std::unique_ptr<BrushEngine>> engines;
    OldTiles old_tiles;

    MirroredPainter(Canvas& canvas, int32_t layer_id, const BrushParams& params, StrokeCopies stroke_copies)
        : doc(canvas), copies(std::move(stroke_copies)) {
        Setup(main, params, layer_id);
        for (const StrokeCopy& copy : copies.copies) {
            engines.push_back(std::make_unique<BrushEngine>());
            Setup(*engines.back(), copy.MapParams(params), layer_id);
        }
    }

    static void Setup(BrushEngine& engine, const BrushParams& params, int32_t layer_id) {
        engine.SetParams(params);
        engine.SetActiveColor(kInk);
        engine.SetStabilizerLevel(static_cast<int>(params.stabilizer));
        engine.SetTargetLayerId(layer_id);
    }

    void Keep(const BrushEngine& engine) {
        for (const auto& [key, tile] : engine.StrokeOldTiles()) {
            old_tiles.emplace(key, tile);
        }
    }

    void Begin(const StrokePoint& first) {
        main.BeginStroke(doc, first);
        Keep(main);
        for (size_t i = 0; i < engines.size(); ++i) {
            engines[i]->BeginStroke(doc, copies.copies[i].MapPoint(first, copies.center));
            Keep(*engines[i]);
        }
    }

    void Update(const StrokePoint& point) {
        main.UpdateStroke(doc, point);
        Keep(main);
        for (size_t i = 0; i < engines.size(); ++i) {
            engines[i]->UpdateStroke(doc, copies.copies[i].MapPoint(point, copies.center));
            Keep(*engines[i]);
        }
    }

    void End() {
        main.EndStroke(doc);
        Keep(main);
        for (const auto& engine : engines) {
            engine->EndStroke(doc);
            Keep(*engine);
        }
    }
};

// O gesto inteiro num documento sem rede.
void PaintOffline(Canvas& doc, const StrokeCopies& copies, const std::vector<StrokePoint>& pts,
                  const BrushParams& params = Brush()) {
    MirroredPainter painter(doc, doc.GetLayer(0)->Id(), params, copies);
    painter.Begin(pts.front());
    for (size_t i = 1; i < pts.size(); ++i) {
        painter.Update(pts[i]);
    }
    painter.End();
}

// O gesto como a tela o manda para a sala: a prévia no documento da sessão e os mesmos pontos.
void PaintViaSession(CoopSession& session, int32_t layer_id, const StrokeCopies& copies,
                     const std::vector<StrokePoint>& pts, const BrushParams& params = Brush()) {
    MirroredPainter painter(*session.Document(), layer_id, params, copies);
    painter.Begin(pts.front());
    const uint32_t ref = session.BeginLocalStroke(layer_id, params, kInk, pts.front(), copies);
    session.TrackLocalStroke(ref, layer_id, &painter.old_tiles);
    for (size_t i = 1; i < pts.size(); ++i) {
        painter.Update(pts[i]);
        session.AddLocalPoint(ref, pts[i]);
    }
    painter.End();
    session.EndLocalStroke(ref, layer_id, painter.old_tiles);
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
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
    std::shared_ptr<Canvas> doc = BuildDocument();
    CoopHost host;
    Guest ana;
    int32_t layer = 0;
    Room() {
        layer = doc->GetLayer(0)->Id();
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = RoomMode::Free;
        cfg.document = doc;
        QString error;
        const bool started = host.Start(cfg, error);
        assert(started);
        ana.Join(host.ServerPort(), "Ana");
    }
    [[nodiscard]] Canvas& GuestDoc() const { return *ana.client->Document(); }
    [[nodiscard]] bool Is(uint64_t h) const { return Hash(*doc) == h && Hash(GuestDoc()) == h; }
};

void TestGuestGesture() {
    std::cout << "[convidado] radial de 6: os dois lados iguais ao gesto sem rede; um desfazer tira tudo\n";
    const StrokeCopies copies = Radial(kRadialCount);
    const std::vector<StrokePoint> pts = Path();
    auto reference = BuildDocument();
    const uint64_t before = Hash(*reference);
    PaintOffline(*reference, copies, pts);
    auto original_only = BuildDocument();
    PaintOffline(*original_only, StrokeCopies{}, pts);
    assert(Hash(*reference) != before && Hash(*reference) != Hash(*original_only));

    Room room;
    assert(room.Is(before));
    size_t copies_seen = 0;
    QObject::connect(&room.host, &CoopSession::remoteStrokeBegan,
                     [&](quint16, quint32, int, double, quint32, bool, const StrokeCopies& seen) {
                         copies_seen = seen.copies.size();
                     });
    PaintViaSession(*room.ana.client, room.layer, copies, pts);
    assert(Hash(room.GuestDoc()) == Hash(*reference));   // a prévia já é o gesto inteiro
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession(); }));
    assert(room.Is(Hash(*reference)));
    assert(copies_seen == copies.copies.size());

    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return room.Is(before); }));   // o bloco de antes voltou inteiro
    assert(!room.ana.client->CanUndoInSession());            // original e cópias saíram num passo
    assert(WaitUntil([&]() { return room.ana.client->CanRedoInSession(); }));
    room.ana.client->RequestRedo();
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    room.host.Leave();
}

void TestHostGesture() {
    std::cout << "[anfitriao] o mesmo gesto feito pelo anfitrião chega inteiro ao convidado\n";
    const StrokeCopies copies = Radial(kRadialCount);
    const std::vector<StrokePoint> pts = Path();
    auto reference = BuildDocument();
    const uint64_t before = Hash(*reference);
    PaintOffline(*reference, copies, pts);

    Room room;
    PaintViaSession(room.host, room.layer, copies, pts);
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    assert(room.host.CanUndoInSession());
    room.host.RequestUndo();
    assert(WaitUntil([&]() { return room.Is(before); }));
    assert(!room.host.CanUndoInSession());
    room.host.Leave();
}

void TestTwoGesturesInARow() {
    std::cout << "[convidado] segundo gesto antes de o primeiro ser confirmado: a prévia das cópias fica\n";
    const StrokeCopies copies = Radial(kRadialCount);
    std::vector<StrokePoint> second = Path();
    for (StrokePoint& pt : second) {
        pt.pos = pt.pos + Vec2(12, 34);
    }
    auto reference = BuildDocument();
    PaintOffline(*reference, copies, Path());
    PaintOffline(*reference, copies, second);

    Room room;
    PaintViaSession(*room.ana.client, room.layer, copies, Path());
    PaintViaSession(*room.ana.client, room.layer, copies, second);   // sem esperar a sala
    assert(Hash(room.GuestDoc()) == Hash(*reference));
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    room.host.Leave();
}

// As cópias pintadas na ordem contrária (o que um anfitrião fora de ordem faria).
StrokeCopies Reversed(StrokeCopies copies) {
    std::reverse(copies.copies.begin(), copies.copies.end());
    return copies;
}

void TestSameOrderOnBothSides() {
    std::cout << "[ordem] dedo: o resultado depende da ordem das cópias, e a sala segue a de quem pintou\n";
    const StrokeCopies copies = Radial(kRadialCount);
    const std::vector<StrokePoint> pts = Path();
    auto reference = BuildDocument();
    PaintOffline(*reference, copies, pts, Finger());
    auto other_order = BuildDocument();
    PaintOffline(*other_order, Reversed(copies), pts, Finger());
    assert(Hash(*reference) != Hash(*other_order));   // este gesto distingue a ordem

    Room room;
    PaintViaSession(*room.ana.client, room.layer, copies, pts, Finger());
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession(); }));
    assert(room.Is(Hash(*reference)));
    room.host.Leave();
}

void TestMessage() {
    std::cout << "[mensagem] as cópias vão e voltam iguais; fora da faixa, a mensagem é recusada\n";
    StrokeBeginMsg begin{7, 3, Brush(), kInk};
    begin.copies = Radial(kRadialCount);
    begin.copies.copies[1].offset = Vec2(-123.25, 80.5);   // linha de espelho solta (F41g)
    const auto back = DecodeStrokeBegin(Encode(begin));
    assert(back && back->copies.copies.size() == begin.copies.copies.size());
    assert(back->copies.center.x == kCenter.x && back->copies.center.y == kCenter.y);
    for (size_t i = 0; i < begin.copies.copies.size(); ++i) {
        const StrokeCopy& sent = begin.copies.copies[i];
        const StrokeCopy& got = back->copies.copies[i];
        assert(sent.m00 == got.m00 && sent.m01 == got.m01 && sent.m10 == got.m10 && sent.m11 == got.m11);
        assert(sent.reflects == got.reflects && sent.angle_rad == got.angle_rad);
        assert(sent.offset.x == got.offset.x && sent.offset.y == got.offset.y);
    }
    const auto plain = DecodeStrokeBegin(Encode(StrokeBeginMsg{7, 3, Brush(), kInk}));
    assert(plain && plain->copies.copies.empty());

    StrokeBeginMsg too_many = begin;
    too_many.copies.copies.assign(kMaxStrokeCopies + 1, StrokeCopy{});
    assert(!DecodeStrokeBegin(Encode(too_many)));
    StrokeBeginMsg stretched = begin;
    stretched.copies.copies[0].m00 = 2;   // não é giro nem espelho: levaria o traço para longe
    assert(!DecodeStrokeBegin(Encode(stretched)));
    StrokeBeginMsg lost_center = begin;
    lost_center.copies.center.x = std::numeric_limits<double>::quiet_NaN();
    assert(!DecodeStrokeBegin(Encode(lost_center)));
    StrokeBeginMsg far_center = begin;
    far_center.copies.center.y = kMaxCanvasCoord * 2;
    assert(!DecodeStrokeBegin(Encode(far_center)));
    for (const double bad : {kMaxCanvasCoord * (kMaxStrokeCopyOffsetFactor + 1), std::numeric_limits<double>::quiet_NaN()}) {
        StrokeBeginMsg far_line = begin;
        far_line.copies.copies[1].offset.y = bad;
        assert(!DecodeStrokeBegin(Encode(far_line)));
    }
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestMessage();
    TestGuestGesture();
    TestHostGesture();
    TestTwoGesturesInARow();
    TestSameOrderOnBothSides();
    std::cout << "CoopSymmetry OK\n";
    return 0;
}
