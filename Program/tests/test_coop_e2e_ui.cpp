// F14/C2 — ponta a ponta PELA INTERFACE: duas janelas do DRAW no mesmo processo. Uma cria a sala
// pelo menu Conexao, a outra entra pelo menu; o convidado cria a propria camada e pinta com o
// mouse; o documento do anfitriao precisa terminar identico ao do convidado.

#include "../src/ui/main_window/startmain.h"
#include "event_wait.hpp"
#include "../src/core/canvas/canvas_snapshot.hpp"
#include "../src/net/coop_linework_messages.hpp"
#include "../src/core/linework/linework_spline.hpp"
#include "../src/net/coop_layer_tree.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/coop/coop_rooms_dialog.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "../src/ui/layers/layer_mask_actions.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/net/coop_plane.hpp"
#include "../src/net/coop_tiles.hpp"
#include "../src/ui/tool_panels/quick_bar_widget.hpp"
#include "canvas_pixel_hash.hpp"

#include <QApplication>
#include <QRadioButton>
#include <QClipboard>
#include <QImage>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QPushButton>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QSpinBox>
#include <QTcpServer>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <cassert>
#include <functional>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWaitMs = 10000;
// Depois que os dois lados ficam iguais, mais um pouco de laço: uma mensagem atrasada que desfizesse
// a igualdade apareceria aqui (localhost entrega em poucos ms; os passos seguintes conferem de novo).
constexpr int kSettleMs = 50;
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

QAction* FindAction(QMenuBar* bar, const QString& menu_title, const QString& text) {
    for (QAction* top : bar->actions()) {
        if (top->menu() && top->text() == menu_title) {
            for (QAction* act : top->menu()->actions()) {
                if (act->text() == text) {
                    return act;
                }
            }
        }
    }
    return nullptr;
}

// Responde a janela "Desenhar junto" como um usuario: cria pela rede local ou entra pelo endereco.
void AutoRespondModals(uint16_t port, const QString& nick) {
    auto* timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, [timer, port, nick]() {
        auto* rooms = qobject_cast<CoopRoomsDialog*>(QApplication::activeModalWidget());
        if (!rooms) {
            return;
        }
        // Nenhuma outra janela para o programa: parar aqui, senao o temporizador responde a proxima.
        timer->stop();
        timer->deleteLater();
        rooms->findChild<QLineEdit*>("editNick")->setText(nick);
        if (rooms->WantsToCreate()) {
            rooms->findChild<QRadioButton*>("radioLan")->setChecked(true);
            rooms->findChild<QLineEdit*>("editCreatePassword")->setText(kPassword);
            rooms->findChild<QSpinBox*>("spinPort")->setValue(port);
            rooms->findChild<QPushButton*>("buttonConfirmCreate")->click();
        } else {
            rooms->findChild<QLineEdit*>("editAddress")->setText(QString("127.0.0.1:%1").arg(port));
            rooms->findChild<QLineEdit*>("editJoinPassword")->setText(kPassword);
            rooms->findChild<QPushButton*>("buttonJoin")->click();
        }
    });
    timer->start(20);
}

uint64_t HashCanvas(const Canvas& canvas) {
    return TestHash::HashCanvasPixels(canvas);
}

void Mouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

// Evento com carimbo de tempo REAL (o estabilizador usa o dt entre eventos).
void MouseAt(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons, quint64 ms) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    ev.setTimestamp(ms);
    QApplication::sendEvent(&target, &ev);
}

void PumpFor(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 5);
    }
}

void DrawStroke(CanvasWidget& widget, QPointF start) {
    Mouse(widget, QEvent::MouseButtonPress, start, Qt::LeftButton);
    for (int i = 1; i <= 10; ++i) {
        Mouse(widget, QEvent::MouseMove, start + QPointF(10.0 * i, 5.0 * i), Qt::LeftButton);
    }
    Mouse(widget, QEvent::MouseButtonRelease, start + QPointF(100.0, 50.0), Qt::NoButton);
    QApplication::processEvents();
}

// Diagnostico quando dois documentos deveriam ser iguais e nao sao: tiles e pixels por camada.
void ReportDivergence(const char* step, const Canvas& host, const Canvas& guest) {
    std::cout << "  DIVERGENCIA em " << step << ": camadas host=" << host.LayerCount()
              << " convidado=" << guest.LayerCount() << std::endl;
    for (size_t i = 0; i < host.LayerCount() && i < guest.LayerCount(); ++i) {
        const Layer* hl = host.GetLayer(i);
        const Layer* gl = guest.GetLayer(i);
        long long diff = 0;
        int max_delta = 0;
        for (int32_t y = 0; y < host.Height(); ++y) {
            for (int32_t x = 0; x < host.Width(); ++x) {
                const Color32 a = hl->Grid().GetPixel(x, y);
                const Color32 b = gl->Grid().GetPixel(x, y);
                const int d = std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b),
                                        std::abs(a.a - b.a)});
                diff += (d > 0) ? 1 : 0;
                max_delta = std::max(max_delta, d);
            }
        }
        std::cout << "    camada " << i << " id host=" << hl->Id() << " conv=" << gl->Id()
                  << " tiles host=" << hl->Grid().ActiveTileCount()
                  << " conv=" << gl->Grid().ActiveTileCount() << " px diferentes=" << diff
                  << " (maior " << max_delta << ")" << std::endl;
    }
}

size_t TotalTiles(const Canvas& canvas) {
    size_t total = 0;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        total += canvas.GetLayer(i)->Grid().ActiveTileCount();
    }
    return total;
}

} // namespace

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    qputenv("LOCALAPPDATA", temp_home.path().toUtf8());
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    QApplication app(argc, argv);
    QTcpServer port_probe;
    assert(port_probe.listen(QHostAddress::Any, 0));
    const uint16_t port = port_probe.serverPort();
    port_probe.close();

    StartMain host_window;
    host_window.resize(1100, 750);
    host_window.show();
    StartMain guest_window;
    guest_window.resize(1100, 750);
    guest_window.show();
    QApplication::processEvents();
    const auto host_doc = host_window.ActiveCanvas();
    const size_t host_tiles_before = TotalTiles(*host_doc);

    std::cout << "[1] Anfitriao cria a sala pelo menu Conexao..." << std::endl;
    AutoRespondModals(port, "Anfitriao");
    QAction* create = FindAction(host_window.menuBar(), "&Conexão", "&Criar sala...");
    assert(create && create->isEnabled());
    create->trigger();
    assert(WaitUntil([&]() { return !create->isEnabled(); }));

    std::cout << "[2] Convidado entra pelo menu Conexao..." << std::endl;
    AutoRespondModals(port, "Bia");
    QAction* join = FindAction(guest_window.menuBar(), "&Conexão", "&Desenhar junto...");
    join->trigger();
    // Documentos novos e vazios ja tem o MESMO hash: esperar pela aba da sala de fato aberta e
    // pelas travas da sessao ativas, nao so por "documento diferente com mesmo hash".
    auto* guest_tabs = guest_window.findChild<QTabBar*>("DocTabBar");
    assert(WaitUntil([&]() {
        const auto doc = guest_window.ActiveCanvas();
        const auto& hooks = guest_window.GetLayerPanelWidget()->CoopHooks();
        return doc && doc != host_doc && guest_tabs &&
               guest_tabs->tabText(guest_tabs->currentIndex()).contains("Sala:") &&
               hooks.in_session && hooks.in_session() &&
               HashCanvas(*doc) == HashCanvas(*host_doc);
    }));
    const auto guest_doc = guest_window.ActiveCanvas();
    std::cout << "  documento da sala aberto no convidado, identico ao do anfitriao" << std::endl;

    std::cout << "[3] Modo padrao: na camada do anfitriao o convidado nao pinta..." << std::endl;
    guest_window.GetCanvasWidget()->SetActiveTool(ToolId::Pen);
    DrawStroke(*guest_window.GetCanvasWidget(), QPointF(500, 300));
    assert(TotalTiles(*guest_doc) == host_tiles_before);

    std::cout << "[4] Convidado cria a propria camada e pinta; o anfitriao recebe..." << std::endl;
    const size_t layers_before = host_doc->LayerCount();
    guest_window.GetLayerPanelWidget()->OnNewLayerClicked();
    assert(WaitUntil([&]() { return host_doc->LayerCount() == layers_before + 1 &&
                                    guest_doc->LayerCount() == layers_before + 1; }));
    const int guest_layer = guest_doc->ActiveLayer()->Id();
    assert(host_doc->FindLayerById(guest_layer) != nullptr);
    // Estado no instante do traco (para o diagnostico, se falhar).
    const Vec2 stroke_start = guest_window.GetCanvasWidget()->MapScreenToCanvas(QPointF(500, 300));
    const Vec2 stroke_end = guest_window.GetCanvasWidget()->MapScreenToCanvas(QPointF(600, 350));
    const int active_at_stroke = guest_doc->ActiveLayer()->Id();
    const bool editable_at_stroke = guest_window.GetLayerPanelWidget()->CoopHooks().in_session &&
                                    guest_doc->ActiveLayer()->Id() == guest_layer;
    Mouse(*guest_window.GetCanvasWidget(), QEvent::MouseButtonPress, QPointF(500, 300), Qt::LeftButton);
    for (int i = 1; i <= 10; ++i) {
        Mouse(*guest_window.GetCanvasWidget(), QEvent::MouseMove,
              QPointF(500, 300) + QPointF(10.0 * i, 5.0 * i), Qt::LeftButton);
    }
    assert(WaitUntil([&]() {
        return host_window.GetCanvasWidget()->CoopStrokes().ActiveCount() == 1;
    }));
    Mouse(*guest_window.GetCanvasWidget(), QEvent::MouseButtonRelease,
          QPointF(500, 300) + QPointF(100.0, 50.0), Qt::NoButton);
    QApplication::processEvents();
    const bool stroke_synced = WaitUntil([&]() {
        return host_doc->FindLayerById(guest_layer)->Grid().ActiveTileCount() > 0 &&
               HashCanvas(*host_doc) == HashCanvas(*guest_doc);
    });
    if (!stroke_synced) {
        ReportDivergence("[4]", *host_doc, *guest_doc);
        std::cout << "    traco de (" << stroke_start.x << "," << stroke_start.y << ") a (" << stroke_end.x << ","
                  << stroke_end.y << ") num documento " << guest_doc->Width() << "x" << guest_doc->Height()
                  << "; ativa=" << active_at_stroke << " (esperada " << guest_layer << ", " << editable_at_stroke
                  << "); widget " << guest_window.GetCanvasWidget()->width() << "x"
                  << guest_window.GetCanvasWidget()->height() << std::endl;
    }
    assert(stroke_synced);
    assert(WaitUntil([&]() {
        return host_window.GetCanvasWidget()->CoopStrokes().ActiveCount() == 0;
    }));
    PumpFor(100);   // garante que os tiles/versoes do Commit(Pen) ja chegaram ao convidado
    // C4 E2E: Balde de tinta na camada do convidado + Undo cooperativo.
    const uint64_t hash_before_bucket = HashCanvas(*host_doc);
    guest_window.GetCanvasWidget()->SetActiveTool(ToolId::Bucket);
    Mouse(*guest_window.GetCanvasWidget(), QEvent::MouseButtonPress, QPointF(200, 200), Qt::LeftButton);
    Mouse(*guest_window.GetCanvasWidget(), QEvent::MouseButtonRelease, QPointF(200, 200), Qt::NoButton);
    QApplication::processEvents();
    assert(WaitUntil([&]() {
        return HashCanvas(*host_doc) != hash_before_bucket &&
               HashCanvas(*host_doc) == HashCanvas(*guest_doc);
    }));
    PumpFor(100);   // garante que os tiles do Commit(Delta) ja chegaram ao convidado
    guest_window.GetCanvasWidget()->Undo();
    const bool undo_synced = WaitUntil([&]() {
        return HashCanvas(*host_doc) == hash_before_bucket &&
               HashCanvas(*guest_doc) == hash_before_bucket;
    });
    if (!undo_synced) {
        std::cout << "  C4 undo debug: before=" << hash_before_bucket
                  << " host=" << HashCanvas(*host_doc)
                  << " guest=" << HashCanvas(*guest_doc) << std::endl;
    }
    assert(undo_synced);
    guest_window.GetCanvasWidget()->SetActiveTool(ToolId::Pen);
    assert(guest_window.GetCanvasWidget()->PerfMonitor().IsCoopActive());
    assert(WaitUntil([&]() {
        return guest_window.GetCanvasWidget()->PerfMonitor().CoopRttMs() >= 0 &&
               guest_window.GetCanvasWidget()->PerfMonitor().CoopSyncMs() >= 0 &&
               host_window.GetCanvasWidget()->PerfMonitor().CoopRttMs() >= 0;
    }));
    std::cout << "  traco do convidado chegou: documentos identicos (RTT e sync medidos no F9)" << std::endl;

    std::cout << "[4b] Convidado usa estabilizador alto com pausa (catch-up): previa == commit..." << std::endl;
    guest_window.GetQuickBarWidget()->SetStabilizerLevel(static_cast<int>(StabilizerLevel::S5));
    CanvasWidget& guest_canvas_w = *guest_window.GetCanvasWidget();
    Mouse(guest_canvas_w, QEvent::MouseButtonPress, QPointF(420, 260), Qt::LeftButton);
    Mouse(guest_canvas_w, QEvent::MouseMove, QPointF(520, 310), Qt::LeftButton);
    Mouse(guest_canvas_w, QEvent::MouseMove, QPointF(600, 360), Qt::LeftButton);
    QElapsedTimer catchup_wait;
    catchup_wait.start();
    while (catchup_wait.elapsed() < 120) {
        QApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    Mouse(guest_canvas_w, QEvent::MouseButtonRelease, QPointF(600, 360), Qt::NoButton);
    const uint64_t preview_hash = HashCanvas(*guest_doc);
    const bool preview_kept = WaitUntil([&]() { return HashCanvas(*host_doc) == preview_hash; });
    if (!preview_kept) {
        ReportDivergence("[4b]", *host_doc, *guest_doc);
    }
    assert(preview_kept);
    assert(HashCanvas(*guest_doc) == preview_hash);

    std::cout << "[4c] Caneta PARADA no meio do traco (tempos reais) e depois retomando: previa == commit..."
              << std::endl;
    constexpr quint64 kTabletStepMs = 5;      // mesa a 200 Hz manda eventos mesmo parada
    constexpr int kConvergeMs = 3000;         // teto para o estabilizador alcancar a caneta (~0,5 s)
    constexpr int kStillTickMs = 40;          // > intervalo do catch-up: ao menos um tique por evento
    guest_window.GetQuickBarWidget()->SetStabilizerLevel(static_cast<int>(StabilizerLevel::L5));
    quint64 ts = 100000;
    QPointF pos(380, 420);
    // Parada mais que 600 ms, a forma automática endireitaria o traço; aqui só o estabilizador interessa, e
    // numa máquina lenta ele passa disso.
    AutoShapeSettings no_auto_shape;
    no_auto_shape.enabled = false;
    guest_canvas_w.SetAutoShapeSettings(no_auto_shape);
    MouseAt(guest_canvas_w, QEvent::MouseButtonPress, pos, Qt::LeftButton, ts);
    for (int i = 0; i < 12; ++i) {
        pos += QPointF(6.0, 2.0);
        MouseAt(guest_canvas_w, QEvent::MouseMove, pos, Qt::LeftButton, ts += kTabletStepMs);
    }
    QElapsedTimer converge;
    converge.start();
    assert(WaitUntil([&]() { return !guest_canvas_w.StrokeCatchingUp(); }, kConvergeMs));
    ts += static_cast<quint64>(converge.elapsed());   // o relogio da mesa anda junto com o tempo real
    for (int i = 0; i < 4; ++i) {   // parada: mesma posicao, eventos continuam chegando
        MouseAt(guest_canvas_w, QEvent::MouseMove, pos, Qt::LeftButton, ts += kTabletStepMs);
        PumpFor(kStillTickMs);
        ts += kStillTickMs;
    }
    for (int i = 0; i < 12; ++i) {
        pos += QPointF(5.0, -4.0);
        MouseAt(guest_canvas_w, QEvent::MouseMove, pos, Qt::LeftButton, ts += kTabletStepMs);
    }
    MouseAt(guest_canvas_w, QEvent::MouseButtonRelease, pos, Qt::NoButton, ts += kTabletStepMs);
    const uint64_t still_preview = HashCanvas(*guest_doc);
    const CanvasPtr still_copy = DeepCopyCanvas(*guest_doc);
    const bool still_kept = WaitUntil([&]() { return HashCanvas(*host_doc) == still_preview; }, 3000);
    if (!still_kept) {
        ReportDivergence("[4c] previa x oficial", *host_doc, *still_copy);
    }
    assert(still_kept);

    std::cout << "[5] Anfitriao pinta na propria camada; o convidado recebe..." << std::endl;
    host_window.GetCanvasWidget()->SetActiveTool(ToolId::Pen);
    const int host_layer = host_doc->GetLayer(0)->Id();
    host_doc->SetActiveLayerIndex(0);
    DrawStroke(*host_window.GetCanvasWidget(), QPointF(300, 200));
    assert(WaitUntil([&]() {
        return guest_doc->FindLayerById(host_layer)->Grid().ActiveTileCount() > 0 &&
               HashCanvas(*host_doc) == HashCanvas(*guest_doc);
    }));

    std::cout << "[6] Painel do anfitriao mostra a faixa do dono na camada do convidado..." << std::endl;
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    bool stripe = false;
    for (QLabel* label : host_window.GetLayerPanelWidget()->findChildren<QLabel*>()) {
        stripe = stripe || label->toolTip() == "Camada de Bia";
    }
    assert(stripe);

    std::cout << "[6b] Convidado organiza pelo painel: pasta, opacidade, duplicar, mesclar..." << std::endl;
    LayerPanelWidget& guest_panel = *guest_window.GetLayerPanelWidget();
    LayerPanelWidget& host_panel = *host_window.GetLayerPanelWidget();
    const auto same_doc = [&]() {
        return Coop::CaptureTree(*host_doc) == Coop::CaptureTree(*guest_doc) &&
               HashCanvas(*host_doc) == HashCanvas(*guest_doc);
    };
    const auto select = [](Canvas& doc, LayerPanelWidget& panel, int layer_id) {
        doc.SetActiveLayerIndex(static_cast<size_t>(doc.FindLayerIndexById(layer_id)));
        panel.SelectionState().SelectSingle(layer_id);
        panel.RefreshList();
    };
    const auto count_folders = [](const Canvas& doc) {
        size_t n = 0;
        for (size_t i = 0; i < doc.LayerCount(); ++i) {
            n += (doc.GetLayer(i)->Type() == LayerType::Folder) ? 1 : 0;
        }
        return n;
    };
    const size_t folders_before = count_folders(*host_doc);
    select(*guest_doc, guest_panel, guest_layer);
    guest_panel.OnAddFolderClicked();
    assert(WaitUntil([&]() { return count_folders(*host_doc) == folders_before + 1 && same_doc(); }));
    std::cout << "  pasta nova do convidado nos dois" << std::endl;
    select(*guest_doc, guest_panel, guest_layer);
    assert(QMetaObject::invokeMethod(&guest_panel, "OnOpacityChanged", Q_ARG(int, 40)));
    assert(WaitUntil([&]() { return std::fabs(host_doc->FindLayerById(guest_layer)->Opacity() - 0.4f) < 1e-6f && same_doc(); }));
    std::cout << "  opacidade 40% na camada dele, nos dois" << std::endl;
    // Camada do anfitriao no modo "cada um na sua": desfeito no mesmo evento, nada sai.
    select(*guest_doc, guest_panel, host_layer);
    const BlendMode host_blend = host_doc->FindLayerById(host_layer)->Mode();
    assert(QMetaObject::invokeMethod(&guest_panel, "OnBlendModeChanged",
                                     Q_ARG(int, static_cast<int>(BlendMode::Multiply))));
    assert(guest_doc->FindLayerById(host_layer)->Mode() == host_blend);
    PumpFor(kSettleMs);
    assert(host_doc->FindLayerById(host_layer)->Mode() == host_blend && same_doc());
    std::cout << "  mesclagem na camada do anfitriao: desfeita na hora, nada enviado" << std::endl;
    assert(guest_panel.CoopRequestsDuplicate(guest_doc->FindLayerById(guest_layer)));
    int copy_id = -1;
    assert(WaitUntil([&]() {
        for (size_t i = 0; i < host_doc->LayerCount(); ++i) {
            const Layer* l = host_doc->GetLayer(i);
            copy_id = (l->Name().find("(cópia)") != std::string::npos) ? l->Id() : copy_id;
        }
        return copy_id > 0 && guest_doc->FindLayerById(copy_id) && same_doc();
    }));
    select(*guest_doc, guest_panel, copy_id);
    guest_panel.OnMergeDownClicked();
    assert(WaitUntil([&]() { return !host_doc->FindLayerById(copy_id) && same_doc(); }));
    std::cout << "  duplicar e mesclar de volta: arvore e pixels iguais nos dois" << std::endl;
    select(*host_doc, host_panel, host_layer);
    assert(QMetaObject::invokeMethod(&host_panel, "OnMoveLayerUpClicked"));
    assert(WaitUntil([&]() { return same_doc(); }));
    std::cout << "  anfitriao reordena pelo painel: igual no convidado" << std::endl;

    std::cout << "[6c] Ferramenta Linework Pen na sala: traco vetorial e pixels nos dois..." << std::endl;
    const auto count_linework = [](const Canvas& doc) {
        size_t n = 0;
        for (size_t i = 0; i < doc.LayerCount(); ++i) {
            n += (doc.GetLayer(i)->IsLinework() && doc.GetLayer(i)->Linework()) ? 1 : 0;
        }
        return n;
    };
    const size_t lw_before = count_linework(*host_doc);
    guest_panel.OnNewLineworkLayerClicked();
    assert(WaitUntil([&]() { return count_linework(*host_doc) == lw_before + 1 &&
                                    count_linework(*guest_doc) == lw_before + 1; }));
    int32_t lw_layer = -1;
    for (size_t i = 0; i < host_doc->LayerCount(); ++i) {
        if (host_doc->GetLayer(i)->IsLinework()) {
            lw_layer = host_doc->GetLayer(i)->Id();
        }
    }
    assert(lw_layer > 0 && guest_doc->FindLayerById(lw_layer));
    select(*guest_doc, guest_panel, lw_layer);
    guest_window.GetCanvasWidget()->SetActiveTool(ToolId::LineworkPen);
    DrawStroke(*guest_window.GetCanvasWidget(), QPointF(420, 220));
    assert(WaitUntil([&]() {
        const Layer* hl = host_doc->FindLayerById(lw_layer);
        const Layer* gl = guest_doc->FindLayerById(lw_layer);
        return hl && gl && hl->Linework() && gl->Linework() &&
               hl->Linework()->Strokes().size() == 1 && gl->Linework()->Strokes().size() == 1 &&
               Coop::SameLineworkStroke(hl->Linework()->Strokes()[0], gl->Linework()->Strokes()[0]) &&
               HashCanvas(*host_doc) == HashCanvas(*guest_doc);
    }));
    const size_t nos = host_doc->FindLayerById(lw_layer)->Linework()->Strokes()[0].nodes.size();
    std::cout << "  Linework Pen: 1 traco de " << nos << " nos, modelo e pixels iguais nos dois" << std::endl;

    std::cout << "[6c2] Corte na sala: o segundo pedaco fica junto do primeiro, embaixo do outro traco..." << std::endl;
    {
        CanvasWidget& canvas = *guest_window.GetCanvasWidget();
        DrawStroke(canvas, QPointF(420, 320));
        const auto strokes_of = [&](const Canvas& doc) -> const std::vector<LineworkStroke>& {
            return doc.FindLayerById(lw_layer)->Linework()->Strokes();
        };
        assert(WaitUntil([&]() { return strokes_of(*host_doc).size() == 2 && strokes_of(*guest_doc).size() == 2; }));
        const LineworkStroke low = strokes_of(*host_doc)[0];
        const LineworkStrokeId high = strokes_of(*host_doc)[1].id;
        const Vec2 middle = SampleAt(low, static_cast<double>(SegmentCount(low)) * 0.45).position;
        const Vec2 at = canvas.CanvasToScreen(middle, Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
        canvas.SetActiveTool(ToolId::LineworkEdit);
        for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent click(type, QPointF(at.x, at.y), canvas.mapToGlobal(QPointF(at.x, at.y)), Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::ControlModifier);
            QApplication::sendEvent(&canvas, &click);
        }
        assert(WaitUntil([&]() { return strokes_of(*host_doc).size() == 3 && HashCanvas(*host_doc) == HashCanvas(*guest_doc); }));
        for (const Canvas* doc : {host_doc.get(), guest_doc.get()}) {
            assert(strokes_of(*doc)[0].id == low.id && strokes_of(*doc)[2].id == high);
        }
    }

    std::cout << "[6d] Convidado e anfitriao colam e importam imagem na sala..." << std::endl;
    QImage stamp(600, 400, QImage::Format_RGBA8888);   // maior que o canvas visivel de um tile
    stamp.fill(QColor(10, 200, 90, 255));
    const QString stamp_path = temp_home.filePath("carimbo.png");
    assert(stamp.save(stamp_path));
    for (StartMain* who : {&guest_window, &host_window}) {
        const size_t layers = host_doc->LayerCount();
        QGuiApplication::clipboard()->setImage(stamp);
        who->GetCanvasWidget()->Paste();
        assert(WaitUntil([&]() { return host_doc->LayerCount() == layers + 1 && same_doc(); }));
        assert(DocumentController::ImportImageAsLayer(*who, stamp_path, nullptr));
        assert(WaitUntil([&]() { return host_doc->LayerCount() == layers + 2 && same_doc(); }));
        const Layer* added = who->ActiveCanvas()->ActiveLayer();
        assert(added && added->Grid().ActiveTileCount() > 0);
        assert(WaitUntil([&]() { return same_doc(); }));
    }
    std::cout << "  colar e importar: camadas e pixels iguais nos dois" << std::endl;

    std::cout << "[6e] Convidado move (setas, arrasto para fora) e recorta na sala..." << std::endl;
    CanvasWidget& mover = *guest_window.GetCanvasWidget();
    const size_t layers_before_move = guest_doc->LayerCount();
    assert(DocumentController::ImportImageAsLayer(guest_window, stamp_path, nullptr));
    assert(WaitUntil([&]() { return guest_doc->LayerCount() == layers_before_move + 1 &&
                                    guest_doc->ActiveLayer()->Grid().ActiveTileCount() > 0 && same_doc(); }));
    const int moved_id = guest_doc->ActiveLayer()->Id();
    PumpFor(kSettleMs);
    const auto changed_and_synced = [&](uint64_t before) {
        const bool ok = WaitUntil([&]() { return HashCanvas(*host_doc) != before && same_doc(); });
        PumpFor(kSettleMs);
        return ok && same_doc();
    };
    uint64_t before_op = HashCanvas(*host_doc);
    for (int i = 0; i < 5; ++i) {
        mover.MoveActiveLayer(3, 2);   // sem esperar: simula a tecla segurada
    }
    assert(changed_and_synced(before_op));
    before_op = HashCanvas(*host_doc);
    mover.SetActiveTool(ToolId::Move);
    Mouse(mover, QEvent::MouseButtonPress, QPointF(500, 300), Qt::LeftButton);
    Mouse(mover, QEvent::MouseMove, QPointF(60, 60), Qt::LeftButton);
    Mouse(mover, QEvent::MouseButtonRelease, QPointF(60, 60), Qt::NoButton);
    assert(changed_and_synced(before_op));
    before_op = HashCanvas(*host_doc);
    // Metade esquerda do que sobrou da camada depois do arrasto.
    const RectI left = guest_doc->FindLayerById(moved_id)->Grid().ContentBounds();
    assert(!left.IsEmpty());
    guest_doc->GetSelection().SelectRect(
        RectI(std::max(0, left.x0), std::max(0, left.y0), (left.x0 + left.x1) / 2, left.y1));
    mover.Cut();
    assert(changed_and_synced(before_op));
    guest_doc->GetSelection().Clear();
    mover.Cut();
    assert(WaitUntil([&]() { return !host_doc->FindLayerById(moved_id) &&
                                    !guest_doc->FindLayerById(moved_id) && same_doc(); }));
    std::cout << "  mover e recortar: documentos iguais nos dois" << std::endl;

    std::cout << "[6f] Mascara de camada na sala: criar, pintar, desativar, mover, liquify, unir..." << std::endl;
    const size_t layers_before_mask = guest_doc->LayerCount();
    assert(DocumentController::ImportImageAsLayer(guest_window, stamp_path, nullptr));
    assert(WaitUntil([&]() { return guest_doc->LayerCount() == layers_before_mask + 1 &&
                                    guest_doc->ActiveLayer()->Grid().ActiveTileCount() > 0 && same_doc(); }));
    PumpFor(kSettleMs);
    const int masked_id = guest_doc->ActiveLayer()->Id();
    const auto mask_crc = [&](const Canvas& doc) {
        const Layer* layer = doc.FindLayerById(masked_id);
        assert(layer);
        return Coop::ComputePlaneCrc32(*layer, Coop::MaskPlaneOf(masked_id));
    };
    const auto mask_synced_from = [&](uint32_t before) {
        const auto same = [&]() { return mask_crc(*host_doc) == mask_crc(*guest_doc) && same_doc(); };
        const bool ok = WaitUntil([&]() { return mask_crc(*host_doc) != before && same(); });
        PumpFor(kSettleMs);
        return ok && same();
    };
    CanvasWidget& painter = *guest_window.GetCanvasWidget();
    // Os pontos daqui são da tela: com fontes largas (Wine) os painéis tomavam a vista e eles caíam fora da
    // camada.
    constexpr int kMinViewWidth = 480;
    if (painter.width() < kMinViewWidth) {
        guest_window.resize(guest_window.width() + kMinViewWidth - painter.width(), guest_window.height());
        PumpFor(kSettleMs);
    }
    const auto masked = [&]() { return guest_doc->FindLayerById(masked_id); };
    select(*guest_doc, guest_panel, masked_id);
    guest_window.GetQuickBarWidget()->SetStabilizerLevel(static_cast<int>(StabilizerLevel::Off));
    uint32_t mask_before = mask_crc(*host_doc);
    LayerMaskActions::Add(guest_panel, *guest_doc, &painter.History(), masked());
    assert(mask_synced_from(mask_before) && host_doc->FindLayerById(masked_id)->HasMask());
    assert(!host_doc->FindLayerById(masked_id)->PaintsOnMask());   // onde se pinta e de cada um

    const uint64_t pixels_before = HashCanvas(*host_doc);
    const uint32_t mask_empty = mask_crc(*host_doc);
    painter.SetActiveTool(ToolId::Pen);
    assert(masked()->PaintsOnMask());
    DrawStroke(painter, QPointF(500, 300));
    assert(mask_synced_from(mask_empty) && HashCanvas(*host_doc) == pixels_before);
    std::cout << "  criar e pintar: a mascara chega, os pixels nao mudam" << std::endl;

    const uint32_t mask_painted = mask_crc(*host_doc);
    painter.Undo();
    assert(mask_synced_from(mask_painted) && mask_crc(*host_doc) == mask_empty);
    painter.Redo();
    assert(mask_synced_from(mask_empty) && mask_crc(*host_doc) == mask_painted);

    LayerMaskActions::SetActive(guest_panel, *guest_doc, &painter.History(), masked(), false);
    assert(mask_synced_from(mask_painted) && !host_doc->FindLayerById(masked_id)->IsMaskActive());
    LayerMaskActions::SetActive(guest_panel, *guest_doc, &painter.History(), masked(), true);
    assert(WaitUntil([&]() { return mask_crc(*host_doc) == mask_painted; }));

    painter.MoveActiveLayer(3, 2);
    assert(mask_synced_from(mask_painted));
    const uint32_t mask_shifted = mask_crc(*host_doc);
    painter.StartTransform();
    Mouse(painter, QEvent::MouseButtonPress, QPointF(520, 310), Qt::LeftButton);
    Mouse(painter, QEvent::MouseMove, QPointF(535, 322), Qt::LeftButton);
    Mouse(painter, QEvent::MouseButtonRelease, QPointF(535, 322), Qt::NoButton);
    painter.ConfirmTransform();
    assert(mask_synced_from(mask_shifted));
    const uint32_t mask_moved = mask_crc(*host_doc);
    painter.SetActiveTool(ToolId::Liquify);
    Mouse(painter, QEvent::MouseButtonPress, QPointF(520, 310), Qt::LeftButton);
    Mouse(painter, QEvent::MouseMove, QPointF(560, 350), Qt::LeftButton);
    Mouse(painter, QEvent::MouseButtonRelease, QPointF(560, 350), Qt::NoButton);
    painter.SetActiveTool(ToolId::Pen);   // sair da ferramenta aplica
    assert(mask_synced_from(mask_moved));
    std::cout << "  desfazer, desativar, mover, Ctrl+T e liquify: mascara igual nos dois" << std::endl;

    const uint32_t mask_last = mask_crc(*host_doc);
    LayerMaskActions::Apply(guest_panel, *guest_doc, &painter.History(), masked());
    assert(mask_synced_from(mask_last) && !host_doc->FindLayerById(masked_id)->HasMask());
    painter.Undo();
    assert(WaitUntil([&]() { return host_doc->FindLayerById(masked_id)->HasMask() &&
                                    mask_crc(*host_doc) == mask_last && mask_crc(*guest_doc) == mask_last && same_doc(); }));
    // Camada do anfitriao no modo "cada um na sua": a mascara dela nao e do convidado.
    select(*guest_doc, guest_panel, host_layer);
    LayerMaskActions::Add(guest_panel, *guest_doc, &painter.History(), guest_doc->FindLayerById(host_layer));
    PumpFor(kSettleMs);
    assert(!guest_doc->FindLayerById(host_layer)->HasMask() && !host_doc->FindLayerById(host_layer)->HasMask());
    // Colar uma camada com mascara leva a mascara.
    select(*guest_doc, guest_panel, masked_id);
    const size_t layers_before_paste = host_doc->LayerCount();
    painter.Copy();
    painter.Paste();
    assert(WaitUntil([&]() { return host_doc->LayerCount() == layers_before_paste + 1 && same_doc() &&
                                    host_doc->FindLayerById(guest_doc->ActiveLayer()->Id()) &&
                                    host_doc->FindLayerById(guest_doc->ActiveLayer()->Id())->HasMask(); }));
    const int pasted_id = guest_doc->ActiveLayer()->Id();
    const uint32_t pasted_crc = Coop::ComputePlaneCrc32(*guest_doc->ActiveLayer(), Coop::MaskPlaneOf(pasted_id));
    assert(pasted_crc == mask_last);
    assert(WaitUntil([&]() {
        return Coop::ComputePlaneCrc32(*host_doc->FindLayerById(pasted_id), Coop::MaskPlaneOf(pasted_id)) == pasted_crc;
    }));
    std::cout << "  unir, desfazer, permissao e colar com mascara: iguais nos dois" << std::endl;

    assert(host_window.GetCanvasWidget()->PerfMonitor().CoopSlowRttMs() == Coop::kSlowRttWarningMs);   // por IP
    std::cout << "[7] Anfitriao encerra a sala..." << std::endl;
    QAction* leave = FindAction(host_window.menuBar(), "&Conexão", "&Encerrar sala");
    assert(leave && leave->isEnabled());
    // O convidado recebe "Sala encerrada" (QMessageBox modal): fecha por temporizador.
    auto* closer = new QTimer(&app);
    bool box_closed = false;
    QObject::connect(closer, &QTimer::timeout, [&box_closed]() {
        if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            box_closed = true;
            box->reject();
        }
    });
    closer->start(20);
    leave->trigger();
    QAction* guest_join = FindAction(guest_window.menuBar(), "&Conexão", "&Desenhar junto...");
    // O aviso e adiado: so parar o temporizador depois de fecha-lo, senao ele trava o passo 8.
    assert(WaitUntil([&]() { return guest_join->isEnabled() && box_closed; }));
    assert(!guest_window.GetCanvasWidget()->PerfMonitor().IsCoopActive());
    assert(!host_window.GetCanvasWidget()->PerfMonitor().IsCoopActive());
    closer->stop();

    std::cout << "[8] C1: fechar aba da sala encerra sessao e apelido persiste..." << std::endl;
    DocumentController::OpenCanvasAsDocument(
        host_window, std::make_shared<Canvas>(320, 240, 300.0), "AbaLimpa");
    QApplication::processEvents();
    AutoRespondModals(port, "AnfitriaoPersistido");
    create->trigger();
    assert(WaitUntil([&]() { return !create->isEnabled(); }));
    host_window.OnCloseActiveTab();
    assert(WaitUntil([&]() { return create->isEnabled(); }));

    StartMain reopened;
    reopened.show();
    QApplication::processEvents();
    QAction* reopened_join = FindAction(reopened.menuBar(), "&Conexão", "&Desenhar junto...");
    assert(reopened_join && reopened_join->isEnabled());
    QString prefilled_addr;
    QString prefilled_nick;
    auto* inspector = new QTimer(&app);
    QObject::connect(inspector, &QTimer::timeout, [&]() {
        if (auto* join_dlg = qobject_cast<CoopRoomsDialog*>(QApplication::activeModalWidget())) {
            prefilled_addr = join_dlg->findChild<QLineEdit*>("editAddress")->text();
            prefilled_nick = join_dlg->findChild<QLineEdit*>("editNick")->text();
            join_dlg->reject();
            inspector->stop();
        }
    });
    inspector->start(20);
    reopened_join->trigger();
    assert(prefilled_nick == "AnfitriaoPersistido");
    assert(prefilled_addr == QString("127.0.0.1:%1").arg(port));

    std::cout << "CoopE2EUi: todos os testes passaram." << std::endl;
    return 0;
}
