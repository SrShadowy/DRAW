// Fila do traço pesado dentro da sala. A janela do DRAW (anfitriã ou convidada) recebe eventos como os
// do sistema; as outras pontas são sessões de rede sem janela. A Bia pinta no meio da fila.
#include "../src/brush/brush_engine.hpp"
#include "../src/net/coop_client.hpp"
#include "../src/net/coop_host.hpp"
#include "../src/ui/canvas/canvas_auto_shape_redraw.hpp"
#include "../src/ui/canvas/canvas_sheet_guide_handler.hpp"
#include "../src/ui/canvas/canvas_stroke_queue.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/coop/coop_rooms_dialog.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "../src/ui/main_window/startmain.h"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QPointer>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>

// Entrega um evento de mouse como o sistema entrega (QEvent::spontaneous). O QtGui a exporta.
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow* window, const QPointF& local, const QPointF& global,
                                      Qt::MouseButtons state, Qt::MouseButton button, QEvent::Type type,
                                      Qt::KeyboardModifiers mods, int timestamp);

using namespace Draw;
using namespace Draw::Coop;
using namespace DrawTest::HeavyStroke;

namespace {

constexpr int kWaitMs = 60000;
constexpr int kModalPollMs = 20;
constexpr int kEventStepMs = 8;
constexpr int kEvents = 40;
constexpr double kHeavySize = 1000.0;
constexpr char kPassword[] = "tinta";
const Color32 kRed(200, 30, 30, 255);
const Color32 kBlue(30, 30, 200, 255);

void Check(bool ok, const char* what) {
    if (!ok) {
        std::cerr << "FALHOU: " << what << std::endl;
        std::abort();
    }
}

template <typename Condition>
void Wait(Condition&& condition, const char* what) {
    Check(DrawTest::WaitFor(condition, kWaitMs), what);
}

uint64_t Hash(const Canvas& canvas) { return TestHash::HashCanvasPixels(canvas); }

uint16_t FreePort() {
    QTcpServer probe;
    Check(probe.listen(QHostAddress::Any, 0), "porta livre");
    return probe.serverPort();
}

// Responde as janelas da sala: criar, entrar, e o aviso de sala encerrada.
class Answers {
public:
    explicit Answers(uint16_t port) : port_(port) {
        timer_.callOnTimeout([this]() { Answer(); });
        timer_.start(kModalPollMs);
    }

private:
    void Answer() {
        QWidget* modal = QApplication::activeModalWidget();
        if (auto* box = qobject_cast<QMessageBox*>(modal)) {
            box->accept();
            return;
        }
        auto* rooms = qobject_cast<CoopRoomsDialog*>(modal);
        if (!rooms || answered_) {
            return;
        }
        answered_ = true;
        rooms->findChild<QLineEdit*>("editNick")->setText("Janela");
        if (rooms->WantsToCreate()) {
            rooms->findChild<QRadioButton*>("radioLan")->setChecked(true);
            rooms->findChild<QLineEdit*>("editCreatePassword")->setText(kPassword);
            rooms->findChild<QSpinBox*>("spinPort")->setValue(port_);
            rooms->findChild<QPushButton*>("buttonConfirmCreate")->click();
        } else {
            rooms->findChild<QLineEdit*>("editAddress")->setText(QString("127.0.0.1:%1").arg(port_));
            rooms->findChild<QLineEdit*>("editJoinPassword")->setText(kPassword);
            rooms->findChild<QPushButton*>("buttonJoin")->click();
        }
    }

    uint16_t port_;
    bool answered_ = false;
    QTimer timer_;
};

void Trigger(StartMain& window, const QString& text) {
    for (QAction* top : window.menuBar()->actions()) {
        if (!top->menu() || top->text() != "&Conexão") {
            continue;
        }
        for (QAction* action : top->menu()->actions()) {
            if (action->text() == text) {
                action->trigger();
                return;
            }
        }
    }
    Check(false, "ação do menu Conexão");
}

// Um convidado sem janela, que pinta no próprio documento e manda para a sala.
struct Bia {
    CoopClient client;
    bool joined = false;

    explicit Bia(uint16_t port) {
        QObject::connect(&client, &CoopClient::joined, [this]() { joined = true; });
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = "Bia";
        cfg.password = kPassword;
        client.Connect(cfg);
        Wait([this]() { return joined && client.IsActive(); }, "a Bia entra");
    }
    ~Bia() { client.Leave(); }

    // Um risco leve que cruza o caminho do traço pesado, na mesma camada.
    void Cross(double x) {
        Canvas& doc = *client.Document();
        const int layer = doc.GetLayer(0)->Id();
        BrushParams pen = PresetAt("builtin_pen", 30.0);
        pen.stabilizer = StabilizerLevel::Off;
        BrushEngine engine;
        engine.SetParams(pen);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(kBlue);
        engine.SetTargetLayerId(layer);
        const auto at = [x](int i) { return StrokePoint(Vec2(x, 200.0 + 60.0 * i), 0.9, 0.0, 0.0, i * 8.0); };
        engine.BeginStroke(doc, at(0));
        const uint32_t ref = client.BeginLocalStroke(layer, pen, kBlue, at(0));
        for (int i = 1; i <= 30; ++i) {
            engine.UpdateStroke(doc, at(i));
            client.AddLocalPoint(ref, at(i));
        }
        engine.EndStroke(doc);
        client.EndLocalStroke(ref, layer, engine.StrokeOldTiles());
    }
};

// A janela do DRAW com o pincel pesado na mão e a folha inteira à vista.
struct Desk {
    StartMain window;
    int clock_ms = 0;

    Desk() {
        window.resize(1300, 850);
        window.show();
        QApplication::processEvents();
    }
    [[nodiscard]] CanvasWidget& View() const { return *window.GetCanvasWidget(); }
    [[nodiscard]] Canvas& Doc() const { return *window.ActiveCanvas(); }
    [[nodiscard]] size_t Queued() const { return CanvasStrokeQueue::PendingCount(View()); }
    [[nodiscard]] bool Idle() { return Queued() == 0 && !window.GetBrushEngine().IsInStroke(); }
    [[nodiscard]] bool DrawingShape() const { return CanvasAutoShapeRedraw::Active(View()); }

    void TakeHeavyBrush(int stabilizer) {
        View().SetActiveTool(ToolId::Pen);
        window.GetBrushEngine().SetParams(PresetAt(kOilRealId, kHeavySize));
        window.GetBrushEngine().SetStabilizerLevel(stabilizer);
        window.GetBrushEngine().SetActiveColor(kRed);
        View().SetZoom(kFitZoom);
        QApplication::processEvents();
    }
    void UseQueue(bool on) {
        InputSettings input = View().GetInputSettings();
        input.stroke_queue = on;
        View().SetInputSettings(input);
    }
    void System(QEvent::Type type, QPointF at, Qt::MouseButtons buttons) {
        clock_ms += kEventStepMs;
        const QPointF local = View().mapTo(&window, at);
        qt_handleMouseEvent(window.windowHandle(), local, window.mapToGlobal(local), buttons, Qt::LeftButton, type,
                            Qt::NoModifier, clock_ms);
    }
    // O traço de uma vez, como o sistema entrega a uma janela ocupada.
    void Sweep(bool release) {
        const auto at = [this](double t) {
            return QPointF(View().width() * (0.25 + 0.5 * t), View().height() * (0.35 + 0.3 * t));
        };
        System(QEvent::MouseButtonPress, at(0), Qt::LeftButton);
        for (int i = 1; i <= kEvents; ++i) {
            System(QEvent::MouseMove, at(static_cast<double>(i) / kEvents), Qt::LeftButton);
        }
        if (release) {
            System(QEvent::MouseButtonRelease, at(1), Qt::NoButton);
        }
    }
};

// Uma reta à mão, tremida, segurada no fim: ao soltar vira a forma automática.
void HoldLine(Desk& desk) {
    constexpr int kMoves = 12;
    constexpr double kShakePx = 4;
    constexpr int kHoldMs = kDefaultAutoShapeHoldMs + 300;   // mais que o tempo de segurar
    QPointF at;
    for (int i = 0; i <= kMoves; ++i) {
        const double t = static_cast<double>(i) / kMoves;
        at = QPointF(desk.View().width() * (0.25 + 0.5 * t),
                     desk.View().height() * (0.35 + 0.3 * t) + (i % 2 == 0 ? 0.0 : kShakePx));
        desk.System(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, at, Qt::LeftButton);
    }
    desk.clock_ms += kHoldMs;
    desk.System(QEvent::MouseButtonRelease, at, Qt::NoButton);
}

// Segura as fatias da forma enquanto existe: o que chega da sala cai no meio dela em qualquer máquina.
class ShapeHeld {
public:
    explicit ShapeHeld(const Desk& desk) {
        for (QObject* child : desk.View().children()) {
            if (dynamic_cast<CanvasAutoShapeRedraw*>(child)) {
                pump_ = child->findChild<QTimer*>();
            }
        }
        Check(pump_ && pump_->isActive(), "a forma está sendo pintada");
        pump_->stop();
    }
    ~ShapeHeld() {
        if (pump_) {
            pump_->start();
        }
    }
    ShapeHeld(const ShapeHeld&) = delete;
    ShapeHeld& operator=(const ShapeHeld&) = delete;

private:
    QPointer<QTimer> pump_;   // some se a forma acabar antes
};

// A maior espera do laço de eventos enquanto existe.
class Freeze {
public:
    Freeze() {
        since_.start();
        timer_.callOnTimeout([this]() { Tick(); });
        timer_.start(1);
    }
    double LongestMs() {
        Tick();
        return longest_ms_;
    }

private:
    void Tick() {
        longest_ms_ = std::max(longest_ms_, static_cast<double>(since_.nsecsElapsed()) / 1e6);
        since_.restart();
    }
    QElapsedTimer since_;
    QTimer timer_;
    double longest_ms_ = 0;
};

// A janela é a anfitriã, no modo em que todos pintam em tudo.
struct HostedRoom {
    uint16_t port = FreePort();
    Answers answers{port};
    Desk desk;
    CoopHost* host = nullptr;
    std::unique_ptr<Bia> bia;

    HostedRoom() {
        DocumentController::OpenCanvasAsDocument(desk.window, MakePaintedSheet(), "Folha");
        Trigger(desk.window, "&Criar sala...");
        host = desk.window.findChild<CoopHost*>();
        Check(host != nullptr, "a sala abre");
        host->SetRoomMode(RoomMode::Free);
        bia = std::make_unique<Bia>(port);
        Check(desk.View().CoopInSession(), "a janela está na sala");
    }
    ~HostedRoom() { host->Leave(); }
    CoopSession& Session() { return *host; }
    void WaitSame(const char* what) {
        Wait([this]() { return desk.Idle() && Hash(desk.Doc()) == Hash(*bia->client.Document()); }, what);
    }
};

// A janela é convidada numa sala sem janela.
struct VisitedRoom {
    uint16_t port = FreePort();
    Answers answers{port};
    std::shared_ptr<Canvas> doc = MakePaintedSheet();
    CoopHost host;
    Desk desk;
    std::unique_ptr<Bia> bia;

    VisitedRoom() {
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = port;
        cfg.mode = RoomMode::Free;
        cfg.document = doc;
        QString error;
        Check(host.Start(cfg, error), "a sala abre");
        Trigger(desk.window, "&Desenhar junto...");
        Wait([this]() { return desk.View().CoopInSession() && Hash(desk.Doc()) == Hash(*doc); }, "a janela entra");
        bia = std::make_unique<Bia>(port);
    }
    ~VisitedRoom() { host.Leave(); }
    CoopSession& Session() { return *desk.window.findChild<CoopClient*>(); }
    // Encerra a sala e devolve o que `look` viu na janela naquele instante. Depois dele vem o aviso, e
    // fechá-lo (Answers) é ação da pessoa: termina na hora o traço ou a forma que faltava.
    template <typename Look>
    auto EndRoom(Look&& look) {
        std::optional<decltype(look())> seen;
        QObject::connect(&Session(), &CoopSession::ended, &desk.window, [&](const QString&) { seen = look(); });
        host.Leave();
        Wait([&]() { return seen && !desk.View().CoopInSession(); }, "a janela percebe o fim da sala");
        return *seen;
    }
    void WaitSame(const char* what) {
        Wait([this]() {
            const uint64_t official = Hash(*doc);
            return desk.Idle() && Hash(desk.Doc()) == official && Hash(*bia->client.Document()) == official;
        }, what);
    }
};

// O mesmo traço com a opção desligada e ligada, com a Bia pintando por cima no meio dele.
template <typename Room>
void TestStrokeTogether(const char* who, int stabilizer) {
    double frozen_ms[2] = {};
    for (const bool queue : {false, true}) {
        Room room;
        room.desk.TakeHeavyBrush(stabilizer);
        room.desk.UseQueue(queue);
        const uint64_t before = Hash(room.desk.Doc());
        Freeze freeze;
        QElapsedTimer total;
        total.start();
        room.desk.Sweep(true);
        Check((room.desk.Queued() > 0) == queue, "a fila se forma só com a opção ligada");
        bool crossed = false;
        QTimer::singleShot(0, [&]() {
            room.bia->Cross(kSheetW * 0.5);
            crossed = true;
        });
        size_t left_when_crossed = 0;
        Wait([&]() {
            left_when_crossed = crossed && left_when_crossed == 0 ? room.desk.Queued() : left_when_crossed;
            return crossed && room.desk.Idle();
        }, "o traço termina");
        const double stroke_ms = static_cast<double>(total.elapsed());
        frozen_ms[queue ? 1 : 0] = freeze.LongestMs();
        std::cout << "  " << who << ", fila " << (queue ? "ligada" : "desligada") << ": maior parada "
                  << freeze.LongestMs() << " ms, traço em " << stroke_ms << " ms, " << left_when_crossed
                  << " itens na fila quando a Bia pintou" << std::endl;
        Check((left_when_crossed > 0) == queue, "a Bia pinta no meio do traço");
        room.WaitSame("todos com o mesmo desenho");
        const uint64_t painted = Hash(room.desk.Doc());
        Check(painted != before, "o traço ficou na folha");

        // Outro traço, e o desfazer com ele ainda na fila: termina, vai para a sala e só ele sai.
        room.desk.Sweep(true);
        room.desk.View().Undo();
        Check(room.desk.Idle(), "o desfazer espera a fila");
        Wait([&]() { return Hash(room.desk.Doc()) == painted; }, "o desfazer tira só o segundo traço");
        room.WaitSame("e o desfeito também é igual em todos");
    }
    Check(frozen_ms[1] < frozen_ms[0], "com a fila a janela para menos");
}

// A forma automática com a opção desligada (de uma vez) e ligada (em fatias, com a Bia pintando no
// meio): todos com o mesmo desenho, e um Ctrl+Z tira só a forma, outro tira o traço à mão.
template <typename Room>
void TestShapeTogether(const char* who) {
    double frozen_ms[2] = {};
    uint64_t shape[2] = {};
    for (const bool sliced : {false, true}) {
        Room room;
        room.desk.TakeHeavyBrush(0);
        room.desk.UseQueue(sliced);
        const uint64_t before = Hash(room.desk.Doc());
        int refused = 0;
        QObject::connect(&room.Session(), &CoopSession::editRejected, &room.desk.window, [&refused]() { ++refused; });
        const auto steps = [&room]() { return room.Session().OwnHistory().done; };
        Freeze freeze;
        HoldLine(room.desk);
        Wait([&]() { return room.desk.Idle(); }, "a forma fica pronta");
        frozen_ms[sliced ? 1 : 0] = freeze.LongestMs();
        std::cout << "  " << who << (sliced ? ", em fatias" : ", de uma vez") << ": maior parada "
                  << frozen_ms[sliced ? 1 : 0] << " ms" << std::endl;
        room.WaitSame("a forma é igual em todos");
        shape[sliced ? 1 : 0] = Hash(room.desk.Doc());
        Check(steps().size() == 2 && steps().back().name == CanvasAutoShapeRedraw::kStepName, "dois passos: traço e forma");
        room.desk.View().Undo();
        Wait([&]() { return steps().size() == 1; }, "um desfazer tira a forma inteira");
        // O convidado espera a resposta do anfitrião, que vem em duas partes.
        Wait([&]() { return Hash(room.desk.Doc()) != shape[sliced ? 1 : 0] && Hash(room.desk.Doc()) != before; },
             "e o traço à mão volta");
        room.WaitSame("igual em todos");
        const uint64_t freehand = Hash(room.desk.Doc());
        room.desk.View().Redo();
        Wait([&]() { return Hash(room.desk.Doc()) == shape[sliced ? 1 : 0]; }, "refazer devolve a forma");
        room.WaitSame("igual em todos");
        room.desk.View().Undo();
        Wait([&]() { return Hash(room.desk.Doc()) == freehand; }, "a forma refeita sai de novo");
        room.desk.View().Undo();
        Wait([&]() { return steps().empty() && Hash(room.desk.Doc()) == before; }, "dois desfazeres limpam tudo");
        room.WaitSame("a folha de antes, em todos");
        Check(refused == 0, "e nenhum pedido foi recusado");

        if (!sliced) {
            continue;
        }
        HoldLine(room.desk);
        Wait([&]() { return room.desk.DrawingShape(); }, "a forma é pintada em fatias");
        bool crossed_midway = false;
        QObject::connect(&room.Session(), &CoopSession::remoteStrokeCommitted, &room.desk.window,
                         [&, bia = room.bia->client.LocalPeerId()](quint16 author, quint32) {
                             crossed_midway = crossed_midway || (author == bia && room.desk.DrawingShape());
                         });
        {
            const ShapeHeld held(room.desk);
            room.bia->Cross(kSheetW * 0.5);
            Wait([&]() { return crossed_midway; }, "o risco da Bia chega no meio da forma");
        }
        Wait([&]() { return room.desk.Idle(); }, "a forma termina");
        room.WaitSame("e todos terminam iguais");
    }
    Check(shape[0] == shape[1], "em fatias sai a mesma forma");
    Check(frozen_ms[1] < frozen_ms[0], "em fatias a janela para menos");
}

// O que pode acontecer na sala com a forma do convidado pela metade.
enum class Interruption { SheetReplaced, LayerRemoved, RoomEnds };

void TestShapeInterrupted(Interruption what, const char* name) {
    std::cout << "  " << name << std::endl;
    VisitedRoom room;
    room.host.RequestAddLayer("Outra", room.doc->GetLayer(0)->Id());
    Wait([&]() { return room.desk.Doc().LayerCount() == room.doc->LayerCount(); }, "a segunda camada chega");
    room.desk.Doc().SetActiveLayerIndex(0);
    room.desk.TakeHeavyBrush(0);
    HoldLine(room.desk);
    Wait([&]() { return room.desk.DrawingShape(); }, "a forma é pintada em fatias");
    const uint64_t before = Hash(room.desk.Doc());
    const size_t layers = room.doc->LayerCount();
    std::optional<ShapeHeld> held(std::in_place, room.desk);
    switch (what) {
        case Interruption::SheetReplaced:
            Check(room.host.ResizeDocument(kSheetW + 256, kSheetH, CanvasAnchor::TopLeft, 300.0), "a folha cresce");
            Wait([&]() { return room.desk.Doc().Width() == kSheetW + 256; }, "a janela recebe a folha nova");
            Check(!room.desk.DrawingShape(), "a forma acabou antes da troca");
            break;
        case Interruption::LayerRemoved:
            Check(IsOk(room.doc->RemoveLayer(0)), "a camada sai");
            room.host.PublishLocalLayerEdits();
            Wait([&]() { return room.desk.Doc().LayerCount() == layers - 1; }, "a janela perde a camada");
            Check(room.desk.DrawingShape(), "no meio da forma");
            break;
        case Interruption::RoomEnds:
            Check(room.EndRoom([&]() { return room.desk.DrawingShape(); }), "no meio da forma");
            held.reset();
            Wait([&]() { return room.desk.Idle(); }, "a forma termina sem a sala");
            Check(Hash(room.desk.Doc()) != before, "e fica na folha");
            DrawTest::PumpEventsFor(3 * kModalPollMs);   // o aviso de sala encerrada
            return;
    }
    held.reset();
    room.WaitSame("todos com o mesmo desenho");
    const uint64_t settled = Hash(room.desk.Doc());
    DrawTest::PumpEventsFor(100);
    Check(Hash(room.desk.Doc()) == settled && room.desk.Idle(), "e nada mais cai nele");
}

// O anfitrião muda o tamanho da folha com a fila da janela pendente (ou, com `finish_first`, já vazia):
// o traço termina no desenho antigo e nada dele cai no novo. Devolve como a folha ficou.
template <typename Room>
uint64_t TestDocumentReplaced(const char* who, bool release, bool finish_first = false) {
    std::cout << "  " << who << (release ? ", já solto" : ", caneta na mesa") << std::endl;
    Room room;
    room.desk.TakeHeavyBrush(0);
    room.desk.Sweep(release);
    Check(room.desk.Queued() > 0, "há fila");
    if (finish_first) {
        Wait([&]() { return room.desk.Idle(); }, "o traço termina antes da troca");
    }
    CoopHost* host = nullptr;
    if constexpr (requires { room.doc; }) {
        host = &room.host;
    } else {
        host = room.host;
    }
    Check(host->ResizeDocument(kSheetW + 256, kSheetH, CanvasAnchor::TopLeft, 300.0), "a folha muda de tamanho");
    Wait([&]() { return room.desk.Doc().Width() == kSheetW + 256; }, "a janela recebe a folha nova");
    Check(room.desk.Queued() == 0, "a fila acabou antes da troca");
    room.WaitSame("a folha nova é igual em todos");
    const uint64_t settled = Hash(room.desk.Doc());
    DrawTest::PumpEventsFor(100);
    Check(Hash(room.desk.Doc()) == settled && room.desk.Idle(), "nada do traço antigo cai nela");
    return settled;
}

// A sala acaba com a fila pendente: o traço continua e termina, só na folha de quem pintou.
void TestRoomEndsMidQueue() {
    VisitedRoom room;
    room.desk.TakeHeavyBrush(0);
    const uint64_t before = Hash(room.desk.Doc());
    room.desk.Sweep(true);
    const size_t queued = room.desk.Queued();
    const size_t left = room.EndRoom([&]() { return room.desk.Queued(); });
    Wait([&]() { return room.desk.Idle(); }, "o traço termina sem a sala");
    std::cout << "  " << queued << " itens guardados, " << left << " ainda lá quando a sala acabou" << std::endl;
    Check(queued > 0 && left > 0, "a sala acabou no meio da fila");
    Check(Hash(room.desk.Doc()) != before, "o traço ficou");
    DrawTest::PumpEventsFor(3 * kModalPollMs);   // o aviso de sala encerrada
}

// Traço de antes da sala, ainda na fila quando ela abre: quem entra recebe o desenho inteiro.
void TestRoomOpensMidQueue() {
    const uint16_t port = FreePort();
    Answers answers(port);
    Desk desk;
    DocumentController::OpenCanvasAsDocument(desk.window, MakePaintedSheet(), "Folha");
    desk.TakeHeavyBrush(0);
    desk.Sweep(true);
    Check(desk.Queued() > 0, "há fila antes da sala");
    Trigger(desk.window, "&Criar sala...");
    Check(desk.View().CoopInSession() && desk.Idle(), "a sala abre com o traço pronto");
    Bia bia(port);
    Check(Hash(*bia.client.Document()) == Hash(desk.Doc()), "quem entra vê o traço inteiro");
    desk.window.findChild<CoopHost*>()->Leave();
}

// A folha cresce pelo centro: as guias do convidado seguem o desenho, também com outra aba à mostra.
void TestGuidesFollowSheet() {
    VisitedRoom room;
    CanvasWidget& view = room.desk.View();
    const std::shared_ptr<Canvas> doc = room.desk.window.ActiveCanvas();
    CanvasSheetGuideHandler::AddAtCenter(view, SheetAxis::Vertical);
    CanvasSheetGuideHandler::AddAtCenter(view, SheetAxis::Horizontal);
    const double x = CanvasSheetGuideHandler::Guides(view).vertical.front();
    const double y = CanvasSheetGuideHandler::Guides(view).horizontal.front();
    const auto grow = [&]() {
        const int32_t width = room.doc->Width() + 200;
        Check(room.host.ResizeDocument(width, room.doc->Height() + 100, CanvasAnchor::Center, 300.0), "a folha cresce");
        Wait([&]() { return doc->Width() == width; }, "a folha nova chega");
    };
    grow();
    Check(CanvasSheetGuideHandler::Guides(view).vertical.front() == x + 100 &&
              CanvasSheetGuideHandler::Guides(view).horizontal.front() == y + 50,
          "as guias seguem");
    DocumentController::OpenCanvasAsDocument(room.desk.window, std::make_shared<Canvas>(400, 300), "Outra");
    CanvasSheetGuideHandler::AddAtCenter(view, SheetAxis::Vertical);
    grow();
    Check(CanvasSheetGuideHandler::Guides(view).vertical.front() == 200, "a outra folha não muda");
    Check(CanvasSheetGuideHandler::State(view).documents.at(doc).vertical.front() == x + 200, "e as da sala seguem");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    Check(temp_home.isValid(), "pasta do teste");
    for (const char* name : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(name, temp_home.path().toUtf8());
    }
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    QApplication app(argc, argv);
    std::cout << "[1] traço pesado na sala, com outra pessoa pintando no meio" << std::endl;
    TestStrokeTogether<HostedRoom>("anfitrião", 0);
    TestStrokeTogether<VisitedRoom>("convidado", 0);
    TestStrokeTogether<VisitedRoom>("convidado com estabilizador", 3);
    std::cout << "[2] a folha troca com fila pendente" << std::endl;
    const uint64_t whole = TestDocumentReplaced<HostedRoom>("anfitrião com o traço pronto", true, true);
    Check(TestDocumentReplaced<HostedRoom>("anfitrião", true) == whole, "com fila, o traço também sai inteiro");
    TestDocumentReplaced<VisitedRoom>("convidado", true);
    TestDocumentReplaced<VisitedRoom>("convidado", false);
    std::cout << "[3] a sala acaba com fila pendente" << std::endl;
    TestRoomEndsMidQueue();
    std::cout << "[4] a sala abre com fila pendente" << std::endl;
    TestRoomOpensMidQueue();
    std::cout << "[5] forma automática com pincel pesado" << std::endl;
    TestShapeTogether<HostedRoom>("anfitrião");
    TestShapeTogether<VisitedRoom>("convidado");
    std::cout << "[6] a sala muda com a forma do convidado pela metade" << std::endl;
    TestShapeInterrupted(Interruption::SheetReplaced, "a folha troca");
    TestShapeInterrupted(Interruption::LayerRemoved, "a camada é apagada");
    TestShapeInterrupted(Interruption::RoomEnds, "a sala acaba");
    std::cout << "[7] guias do convidado quando a folha cresce" << std::endl;
    TestGuidesFollowSheet();
    std::cout << "CoopStrokeQueueUi: todos os testes passaram." << std::endl;
    return 0;
}
