// F11 — Canvas Flutuante (overlay arrastavel).
// Contrato: o MESMO CanvasWidget e reparentado para uma janela Qt::Tool; nunca um segundo
// canvas (G6 = 1). Solto, o documento continua o mesmo e os atalhos globais continuam valendo.

#include "../src/ui/main_window/startmain.h"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/canvas/canvas_drop_handler.hpp"
#include "../src/ui/canvas/floating_canvas_host.hpp"
#include "../src/ui/canvas/canvas_snapshot_view.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/io/layout_state_io.hpp"
#include "../src/io/state_crc32.hpp"
#include "../src/core/base/types.hpp"
#include "../src/ui/workspace/window_layout_builder.hpp"

#include <QApplication>
#include <cmath>
#include <cstring>
#include <fstream>
#include <QKeyEvent>
#include <QLabel>
#include <QMetaObject>
#include <QStandardPaths>
#include <QFile>
#include <QMouseEvent>
#include <QTabBar>
#include <QToolButton>
#include <QTemporaryDir>
#include <cassert>
#include <filesystem>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

void SendKey(QWidget& target, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QKeyEvent press(QEvent::KeyPress, key, mods);
    QApplication::sendEvent(&target, &press);
    QKeyEvent release(QEvent::KeyRelease, key, mods);
    QApplication::sendEvent(&target, &release);
    QApplication::processEvents();
}

// v1 congelada: header antigo, sem canvas flutuante. Copia de proposito (contrato de arquivo).
struct LegacyV1Header {
    char magic[8];
    uint32_t version;
    int32_t win_x, win_y, win_w, win_h;
    uint8_t maximized, color_tab_index, active_tool_id, active_category;
    uint8_t stabilizer_level, transparent_active;
    uint16_t reserved;
    int32_t dock_layer_width, dock_tool_width, dock_color_width, dock_scratchpad_width;
    uint32_t primary_color_rgba, secondary_color_rgba;
    uint32_t preset_id_len, qt_geometry_len, qt_window_state_len;
    uint32_t payload_crc32;
};

void WriteLegacyV1(const std::string& path, const LayoutSnapshot& s) {
    LegacyV1Header hdr{};
    std::memcpy(hdr.magic, kLayoutStateMagic, sizeof(kLayoutStateMagic));
    hdr.version = kLayoutStateVersionV1;
    hdr.win_x = s.win_x;
    hdr.win_y = s.win_y;
    hdr.win_w = s.win_w;
    hdr.win_h = s.win_h;
    hdr.maximized = s.maximized;
    hdr.color_tab_index = s.color_tab_index;
    hdr.active_tool_id = s.active_tool_id;
    hdr.active_category = s.active_category;
    hdr.stabilizer_level = s.stabilizer_level;
    hdr.transparent_active = s.transparent_active;
    hdr.dock_layer_width = s.dock_layer_width;
    hdr.dock_tool_width = s.dock_tool_width;
    hdr.dock_color_width = s.dock_color_width;
    hdr.dock_scratchpad_width = s.dock_scratchpad_width;
    hdr.primary_color_rgba = s.primary_color_rgba;
    hdr.secondary_color_rgba = s.secondary_color_rgba;
    hdr.preset_id_len = static_cast<uint32_t>(s.active_preset_id.size());
    hdr.qt_geometry_len = static_cast<uint32_t>(s.qt_geometry.size());
    hdr.qt_window_state_len = static_cast<uint32_t>(s.qt_window_state.size());

    uint32_t crc = UpdateCrc32(&hdr, offsetof(LegacyV1Header, payload_crc32));
    if (!s.active_preset_id.empty()) {
        crc = UpdateCrc32(s.active_preset_id.data(), s.active_preset_id.size(), crc);
    }
    if (!s.qt_geometry.empty()) {
        crc = UpdateCrc32(s.qt_geometry.data(), s.qt_geometry.size(), crc);
    }
    if (!s.qt_window_state.empty()) {
        crc = UpdateCrc32(s.qt_window_state.data(), s.qt_window_state.size(), crc);
    }
    hdr.payload_crc32 = ~crc;

    std::ofstream out(path, std::ios::binary);
    assert(out.is_open());
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    out.write(s.active_preset_id.data(), static_cast<std::streamsize>(s.active_preset_id.size()));
    out.write(reinterpret_cast<const char*>(s.qt_geometry.data()),
              static_cast<std::streamsize>(s.qt_geometry.size()));
    out.write(reinterpret_cast<const char*>(s.qt_window_state.data()),
              static_cast<std::streamsize>(s.qt_window_state.size()));
}

// Cada cenario roda com layout limpo: a geometria flutuante persiste de proposito (Teste 4),
// entao herda-la entre cenarios mascararia o que cada um testa.
void ResetLayoutFile() {
    QFile::remove(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                  + "/draw_layout.bin");
}

int CanvasCount(const StartMain& window) {
    return static_cast<int>(window.findChildren<CanvasWidget*>().size());
}

// F11b: duas abas reais ("A" e "B"), nao modificadas (fechar nao abre dialogo de salvar).
void OpenTwoDocuments(StartMain& window) {
    constexpr int32_t kSide = 256;
    constexpr double kDpi = 72.0;
    DocumentController::OpenCanvasAsDocument(window, std::make_shared<Canvas>(kSide, kSide, kDpi),
                                             "A.draw", "");
    DocumentController::OpenCanvasAsDocument(window, std::make_shared<Canvas>(kSide, kSide, kDpi),
                                             "B.draw", "");
    QApplication::processEvents();
}

CanvasSnapshotView* MainSnapshot(StartMain& window) {
    for (auto* view : window.findChildren<CanvasSnapshotView*>()) {
        if (view->window() == &window) {
            return view;
        }
    }
    return nullptr;
}

std::unique_ptr<StartMain> MakeWindow() {
    ResetLayoutFile();
    auto window = std::make_unique<StartMain>();
    window->resize(1200, 800);
    window->show();
    window->activateWindow();
    QApplication::processEvents();
    return window;
}

} // namespace

static void TestSingleWidgetAndToggle() {
    std::cout << "[Teste 1] soltar/reencaixar mantem UM CanvasWidget e o mesmo documento..."
              << std::endl;
    ResetLayoutFile();
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* canvas = window.GetCanvasWidget();
    auto canvas_ptr = window.ActiveCanvas();
    assert(canvas && canvas_ptr);
    assert(CanvasCount(window) == 1);
    assert(!window.IsCanvasFloating());
    assert(canvas->window() == &window);

    assert(window.FloatCanvas());
    QApplication::processEvents();
    assert(window.IsCanvasFloating());
    assert(canvas->window() == window.GetFloatingCanvasHost());
    assert(canvas->window() != &window);
    assert(CanvasCount(window) == 1);               // nunca duplica
    assert(window.ActiveCanvas() == canvas_ptr);    // mesmo documento
    auto* placeholder = window.findChild<QLabel*>("CanvasFloatingPlaceholder");
    assert(placeholder && placeholder->isVisible());

    window.DockCanvas();
    QApplication::processEvents();
    assert(!window.IsCanvasFloating());
    assert(canvas->window() == &window);
    assert(CanvasCount(window) == 1);
    assert(!placeholder->isVisible());
    assert(window.ActiveCanvas() == canvas_ptr);
}

static void TestShortcutsAndOwnerWhileFloating() {
    std::cout << "[Teste 2] atalhos globais e drop continuam valendo com o canvas solto..."
              << std::endl;
    ResetLayoutFile();
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* panel = window.GetToolPanelWidget();
    auto* canvas = window.GetCanvasWidget();
    assert(panel && canvas);

    panel->SelectTool(ToolId::Pen);
    canvas->setFocus();
    QApplication::processEvents();
    SendKey(*canvas, Qt::Key_B);
    assert(panel->CurrentToolId() == ToolId::Brush);

    assert(window.FloatCanvas());
    QApplication::processEvents();
    canvas->setFocus();
    QApplication::processEvents();
    assert(canvas->window() == window.GetFloatingCanvasHost());

    // O resolvedor de janela dona precisa reconhecer a flutuante (KeymapManager e drop usam).
    assert(FloatingCanvasHost::OwnerOf(canvas) == &window);
    assert(FloatingCanvasHost::IsOwnedWindowActive(&window));

    SendKey(*canvas, Qt::Key_P);
    std::cout << "    ferramenta apos 'P' flutuando: " << static_cast<int>(panel->CurrentToolId())
              << " (esperado " << static_cast<int>(ToolId::Pen) << ")" << std::endl;
    assert(panel->CurrentToolId() == ToolId::Pen);

    // Acoes de menu (Ctrl+A/Ctrl+D, que antes eram fixas no canvas) valem com a janela flutuante.
    SendKey(*canvas, Qt::Key_A, Qt::ControlModifier);
    assert(window.ActiveCanvas()->GetSelection().HasSelection());
    SendKey(*canvas, Qt::Key_D, Qt::ControlModifier);
    assert(!window.ActiveCanvas()->GetSelection().HasSelection());

    window.DockCanvas();
    QApplication::processEvents();
}

static void TestMappingRoundTrip() {
    std::cout << "[Teste 3] MapScreenToCanvas/CanvasToScreen identicos encaixado e solto..."
              << std::endl;
    ResetLayoutFile();
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* canvas = window.GetCanvasWidget();
    assert(canvas);

    auto round_trip = [canvas]() {
        const Vec2 point(37.5, 61.25);
        const Vec2 screen = canvas->CanvasToScreen(point, Vec2(canvas->width() * 0.5,
                                                               canvas->height() * 0.5));
        return canvas->MapScreenToCanvas(QPointF(screen.x, screen.y));
    };

    const Vec2 docked = round_trip();
    assert(std::abs(docked.x - 37.5) < 1e-3 && std::abs(docked.y - 61.25) < 1e-3);

    assert(window.FloatCanvas());
    QApplication::processEvents();
    assert(canvas->width() > 100 && canvas->height() > 100);

    const Vec2 floating = round_trip();
    assert(std::abs(floating.x - 37.5) < 1e-3 && std::abs(floating.y - 61.25) < 1e-3);

    window.DockCanvas();
    QApplication::processEvents();
}

static void TestGeometryPersists() {
    std::cout << "[Teste 4] snapshot grava/restaura geometria e estado flutuante..."
              << std::endl;
    ResetLayoutFile();
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    assert(window.FloatCanvas());
    QApplication::processEvents();
    auto* host = window.GetFloatingCanvasHost();
    assert(host);
    host->setGeometry(140, 120, 640, 480);
    QApplication::processEvents();

    LayoutSnapshot saved = WindowLayoutBuilder::CaptureSnapshot(window);
    assert(saved.canvas_floating == 1);

    window.DockCanvas();
    QApplication::processEvents();
    assert(!window.IsCanvasFloating());

    WindowLayoutBuilder::ApplySnapshot(window, saved);
    QApplication::processEvents();
    assert(window.IsCanvasFloating());
    assert(host->geometry() == QRect(140, 120, 640, 480));

    window.DockCanvas();
    QApplication::processEvents();
}

static void TestVersionTolerance() {
    std::cout << "[Teste 5] v1 (sem canvas flutuante) abre; v2 faz round-trip..." << std::endl;
    QTemporaryDir tmp;
    assert(tmp.isValid());
    const std::string v2_path = (std::filesystem::path(tmp.path().toStdString()) / "v2.bin").string();
    const std::string v1_path = (std::filesystem::path(tmp.path().toStdString()) / "v1.bin").string();

    LayoutSnapshot in;
    in.win_w = 1600;
    in.dock_layer_width = 275;
    in.canvas_floating = 1;
    in.floating_x = 300;
    in.floating_y = 200;
    in.floating_w = 700;
    in.floating_h = 520;
    in.active_preset_id = "ink_gpen";
    in.qt_geometry = {1, 2, 3, 4};
    in.qt_window_state = {5, 6, 7};
    assert(LayoutStateIO::Save(v2_path, in));

    LayoutSnapshot out;
    assert(LayoutStateIO::Load(v2_path, out));
    assert(out.win_w == 1600);
    assert(out.canvas_floating == 1);
    assert(out.floating_x == 300 && out.floating_y == 200);
    assert(out.floating_w == 700 && out.floating_h == 520);
    assert(out.active_preset_id == "ink_gpen");

    // v1 real: escrito com o layout CONGELADO da v1 (independente do codigo de producao),
    // para provar que um draw_layout.bin antigo continua abrindo.
    WriteLegacyV1(v1_path, in);
    LayoutSnapshot legacy;
    assert(LayoutStateIO::Load(v1_path, legacy));
    assert(legacy.win_w == 1600);
    assert(legacy.dock_layer_width == 275);
    assert(legacy.active_preset_id == "ink_gpen");
    assert(legacy.canvas_floating == 0);   // default da v1
}

static void TestTabSwitchWhileFloating() {
    std::cout << "[Teste 6] troca de aba e desenho funcionam com o canvas solto..." << std::endl;
    ResetLayoutFile();
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* canvas = window.GetCanvasWidget();
    assert(window.FloatCanvas());
    QApplication::processEvents();
    assert(canvas->window() == window.GetFloatingCanvasHost());

    // Troca de documento com o canvas solto: SetCanvas continua no mesmo widget.
    const int before = CanvasCount(window);
    const bool invoked = QMetaObject::invokeMethod(&window, "OnTabChanged",
                                                  Qt::DirectConnection, Q_ARG(int, 0));
    assert(invoked);
    QApplication::processEvents();
    assert(CanvasCount(window) == before);
    assert(canvas->window() == window.GetFloatingCanvasHost());
    assert(window.IsCanvasFloating());

    window.DockCanvas();
    QApplication::processEvents();
}

static void TestTabAndCloseRedock() {
    std::cout << "[Teste 7] TAB e fechar a janela flutuante reencaixam (canvas nunca some)..."
              << std::endl;
    ResetLayoutFile();
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* canvas = window.GetCanvasWidget();
    assert(window.FloatCanvas());
    QApplication::processEvents();
    assert(window.IsCanvasFloating());

    // TAB nao pode "imersar" uma janela que nao tem o canvas: reencaixa antes.
    const bool invoked = QMetaObject::invokeMethod(&window, "ToggleImmersiveMode",
                                                   Qt::DirectConnection);
    assert(invoked);
    QApplication::processEvents();
    assert(window.IsImmersiveMode());
    assert(!window.IsCanvasFloating());
    assert(canvas->window() == &window);
    QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    QApplication::processEvents();
    assert(!window.IsImmersiveMode());

    // Fechar a janela flutuante reencaixa em vez de destruir o canvas.
    assert(window.FloatCanvas());
    QApplication::processEvents();
    auto* host = window.GetFloatingCanvasHost();
    assert(host && host->IsAttached());
    const bool closed = host->close();
    QApplication::processEvents();
    assert(!closed);                       // closeEvent foi recusado
    assert(!window.IsCanvasFloating());
    assert(canvas->window() == &window);
    assert(CanvasCount(window) == 1);
}

static void TestQuickBarButtonAndTabTearOff() {
    std::cout << "[Teste 8] botao Destacar na QuickBar e arrastar aba para fora..." << std::endl;
    ResetLayoutFile();
    StartMain window;
    window.resize(1200, 800);
    window.show();
    QApplication::processEvents();

    auto* qb = window.GetQuickBarWidget();
    assert(qb);
    emit qb->floatToggled();
    QApplication::processEvents();
    assert(window.IsCanvasFloating());
    emit qb->floatToggled();
    QApplication::processEvents();
    assert(!window.IsCanvasFloating());

    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    assert(tabs && tabs->count() >= 1);
    const QPointF start = tabs->tabRect(0).center();
    const QPointF outside(start.x(), start.y() + tabs->height() + FloatingCanvasHost::kTabTearOffMarginPx + 10);
    QMouseEvent press(QEvent::MouseButtonPress, start, start, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent move(QEvent::MouseMove, outside, outside, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, outside, outside, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(tabs, &press);
    QApplication::sendEvent(tabs, &move);
    QApplication::sendEvent(tabs, &release);
    QApplication::processEvents();
    assert(window.IsCanvasFloating());
}

static void TestDetachOneTabKeepsOthersDocked() {
    std::cout << "[Teste 9] destacar UMA aba: a outra segue encaixada e editavel..." << std::endl;
    auto window_ptr = MakeWindow();
    StartMain& window = *window_ptr;
    OpenTwoDocuments(window);
    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    auto* canvas = window.GetCanvasWidget();
    assert(tabs && tabs->count() == 2);
    tabs->setCurrentIndex(0);
    QApplication::processEvents();
    const auto doc_a = window.ActiveCanvas();

    assert(window.FloatDocument(0));
    QApplication::processEvents();
    auto* host_a = window.GetFloatingCanvasHost(0);
    assert(host_a && host_a->IsAttached());
    assert(canvas->window() == host_a);
    assert(window.ActiveCanvas() == doc_a);
    assert(!tabs->isTabVisible(0) && tabs->isTabVisible(1));
    assert(CanvasCount(window) == 1);
    // Ainda ha aba encaixada: sem placeholder; a area central mostra o retrato clicavel.
    auto* placeholder = window.findChild<QLabel*>("CanvasFloatingPlaceholder");
    auto* main_snapshot = MainSnapshot(window);
    assert(placeholder && !placeholder->isVisible());
    assert(main_snapshot && main_snapshot->isVisible());

    // Clicar no retrato central volta a editar "B" na janela principal.
    emit main_snapshot->clicked();
    QApplication::processEvents();
    assert(tabs->currentIndex() == 1);
    assert(window.ActiveCanvas() != doc_a);
    assert(canvas->window() == &window);
    assert(!host_a->IsAttached() && host_a->isVisible());   // "A" segue solto, como retrato
    assert(!main_snapshot->isVisible());
    assert(!window.IsCanvasFloating());

    // Focar a janela de "A" traz o canvas vivo de volta para ela.
    emit host_a->activated();
    QApplication::processEvents();
    assert(tabs->currentIndex() == 0);
    assert(window.ActiveCanvas() == doc_a);
    assert(canvas->window() == host_a);
    assert(window.IsCanvasFloating());
    assert(CanvasCount(window) == 1);
}

static void TestPerWindowViewAndDockPreservesDocument() {
    std::cout << "[Teste 10] cada janela guarda a propria vista; reencaixar preserva o documento..."
              << std::endl;
    auto window_ptr = MakeWindow();
    StartMain& window = *window_ptr;
    OpenTwoDocuments(window);
    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    auto* canvas = window.GetCanvasWidget();
    tabs->setCurrentIndex(0);
    QApplication::processEvents();
    const auto doc_a = window.ActiveCanvas();
    const HistoryManager* history_a = &canvas->History();

    constexpr double kZoomFloating = 2.0;
    constexpr double kZoomMain = 0.5;
    assert(window.FloatDocument(0));
    QApplication::processEvents();
    ViewState floating_view = canvas->GetViewState();
    floating_view.SetZoom(kZoomFloating);
    canvas->ApplyViewState(floating_view);

    emit MainSnapshot(window)->clicked();   // vai para "B" na principal
    QApplication::processEvents();
    ViewState main_view = canvas->GetViewState();
    main_view.SetZoom(kZoomMain);
    canvas->ApplyViewState(main_view);

    emit window.GetFloatingCanvasHost(0)->activated();
    QApplication::processEvents();
    assert(std::abs(canvas->ViewportZoom() - kZoomFloating) < 1e-9);
    emit MainSnapshot(window)->clicked();
    QApplication::processEvents();
    assert(std::abs(canvas->ViewportZoom() - kZoomMain) < 1e-9);

    // Reencaixar "A" pela propria janela (fechar = reencaixar), com ela ativa.
    emit window.GetFloatingCanvasHost(0)->activated();
    QApplication::processEvents();
    auto* host_a = window.GetFloatingCanvasHost(0);
    assert(!host_a->close());
    QApplication::processEvents();
    assert(!window.IsDocumentFloating(0));
    assert(tabs->isTabVisible(0) && tabs->currentIndex() == 0);
    assert(window.ActiveCanvas() == doc_a);
    assert(&canvas->History() == history_a);          // mesmo historico (undo/redo intactos)
    assert(std::abs(canvas->ViewportZoom() - kZoomFloating) < 1e-9);   // vista veio junto
    assert(canvas->window() == &window);
    assert(!host_a->isVisible());
}

static void TestCloseTabsWithFloatingWindows() {
    std::cout << "[Teste 11] fechar aba destacada/encaixada nunca destroi o CanvasWidget..."
              << std::endl;
    auto window_ptr = MakeWindow();
    StartMain& window = *window_ptr;
    OpenTwoDocuments(window);
    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    auto* canvas = window.GetCanvasWidget();
    tabs->setCurrentIndex(0);
    QApplication::processEvents();
    const auto doc_a = window.ActiveCanvas();
    assert(window.FloatDocument(0));
    QApplication::processEvents();

    // Fechar a aba ENCAIXADA ("B") nao arranca o usuario da janela flutuante de "A".
    const bool closed_b = QMetaObject::invokeMethod(&window, "OnTabCloseRequested",
                                                    Qt::DirectConnection, Q_ARG(int, 1));
    assert(closed_b);
    QApplication::processEvents();
    assert(tabs->count() == 1);
    assert(window.ActiveCanvas() == doc_a);
    assert(window.IsCanvasFloating());
    assert(canvas->window() == window.GetFloatingCanvasHost());
    auto* placeholder = window.findChild<QLabel*>("CanvasFloatingPlaceholder");
    assert(placeholder->isVisible());                  // nenhuma aba encaixada sobrou

    // Fechar a aba destacada (Ctrl+W com ela ativa): a janela some, o canvas sobrevive.
    window.OnCloseActiveTab();
    QApplication::processEvents();
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    assert(CanvasCount(window) == 1);
    assert(window.GetCanvasWidget() == canvas);
    assert(canvas->window() == &window);
    assert(!window.IsCanvasFloating());
    assert(tabs->count() == 1 && tabs->isTabVisible(0));
    assert(window.findChildren<FloatingCanvasHost*>().isEmpty());
}

static void TestImmersiveDocksAllTabs() {
    std::cout << "[Teste 12] TAB reencaixa TODAS as abas destacadas..." << std::endl;
    auto window_ptr = MakeWindow();
    StartMain& window = *window_ptr;
    OpenTwoDocuments(window);
    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    auto* canvas = window.GetCanvasWidget();
    assert(window.FloatDocument(0));
    assert(window.FloatDocument(1));
    QApplication::processEvents();
    assert(window.IsDocumentFloating(0) && window.IsDocumentFloating(1));
    assert(window.GetFloatingCanvasHost(0) != window.GetFloatingCanvasHost(1));
    assert(window.findChild<QLabel*>("CanvasFloatingPlaceholder")->isVisible());
    assert(CanvasCount(window) == 1);

    QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    QApplication::processEvents();
    assert(window.IsImmersiveMode());
    assert(!window.IsDocumentFloating(0) && !window.IsDocumentFloating(1));
    assert(tabs->isTabVisible(0) && tabs->isTabVisible(1));
    assert(canvas->window() == &window);
    QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    QApplication::processEvents();
}

static QToolButton* TabButton(QTabBar* tabs, int index, const char* name) {
    QWidget* holder = tabs->tabButton(index, QTabBar::RightSide);
    return holder ? holder->findChild<QToolButton*>(name) : nullptr;
}

static void TestTitleButtons() {
    std::cout << "[Teste 13] icones ◇/× em cada aba e na janela flutuante..." << std::endl;
    auto window_ptr = MakeWindow();
    StartMain& window = *window_ptr;
    OpenTwoDocuments(window);
    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    auto* canvas = window.GetCanvasWidget();
    assert(tabs && tabs->count() == 2);
    tabs->setCurrentIndex(0);
    QApplication::processEvents();

    // Toda aba (inclusive as abertas depois) tem ◇ e ×, visiveis, com icone do estilo.
    for (int i = 0; i < tabs->count(); ++i) {
        auto* tab_float = TabButton(tabs, i, "DocTabFloatButton");
        auto* tab_close = TabButton(tabs, i, "DocTabCloseButton");
        assert(tab_float && tab_close);
        assert(tab_float->isVisible() && tab_close->isVisible());
        assert(!tab_float->icon().isNull() && !tab_close->icon().isNull());
    }
    for (auto* arrow : tabs->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) {
        assert(!arrow->isVisible());   // setas de rolagem da QTabBar nao aparecem com espaco
    }

    // ◇ da aba "B" (nao ativa) desacopla "B" — a aba clicada, nao a ativa.
    TabButton(tabs, 1, "DocTabFloatButton")->click();
    QApplication::processEvents();
    assert(window.IsDocumentFloating(1) && !window.IsDocumentFloating(0));
    assert(canvas->window() == window.GetFloatingCanvasHost(1));

    // ◇ da janela flutuante reencaixa; × fecha o documento dela.
    auto* host_b = window.GetFloatingCanvasHost(1);
    auto* host_dock = host_b->findChild<QToolButton*>("FloatingCanvasDockButton");
    auto* host_close = host_b->findChild<QToolButton*>("FloatingCanvasCloseButton");
    assert(host_dock && host_close);
    host_dock->click();
    QApplication::processEvents();
    assert(!window.IsDocumentFloating(1) && tabs->isTabVisible(1));

    TabButton(tabs, 1, "DocTabFloatButton")->click();
    QApplication::processEvents();
    assert(window.IsDocumentFloating(1));
    host_close->click();
    QApplication::processEvents();
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    assert(tabs->count() == 1);
    assert(CanvasCount(window) == 1 && window.GetCanvasWidget() == canvas);
    assert(canvas->window() == &window);

    // × da aba fecha o documento (a ultima vira um "Sem titulo" novo, como Ctrl+W).
    const auto before = window.ActiveCanvas();
    TabButton(tabs, 0, "DocTabCloseButton")->click();
    QApplication::processEvents();
    assert(window.ActiveCanvas() != before);
    assert(tabs->count() == 1 && TabButton(tabs, 0, "DocTabFloatButton"));
}

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);

    TestSingleWidgetAndToggle();
    TestShortcutsAndOwnerWhileFloating();
    TestMappingRoundTrip();
    TestGeometryPersists();
    TestVersionTolerance();
    TestTabSwitchWhileFloating();
    TestTabAndCloseRedock();
    TestQuickBarButtonAndTabTearOff();
    TestDetachOneTabKeepsOthersDocked();
    TestPerWindowViewAndDockPreservesDocument();
    TestCloseTabsWithFloatingWindows();
    TestImmersiveDocksAllTabs();
    TestTitleButtons();
    std::cout << "FloatingCanvas: todos os testes passaram." << std::endl;
    return 0;
}
