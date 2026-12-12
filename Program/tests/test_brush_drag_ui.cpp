// F36c — Ctrl+Alt + arrastar muda o tamanho (vertical) e a densidade (horizontal) do pincel, pedido
// do vakim. Aqui: o sentido de cada eixo no anexo do settings.bin (v2, lendo o v1), a página das
// Preferências e, na StartMain real por eventos de mouse e de caneta, que o arraste muda só o eixo
// arrastado no ritmo de `[`/`]`, não pinta, prende o anel no ponto inicial, obedece à preferência de
// sentido e deixa o Alt sozinho pegando cor.
#include "../src/io/user_settings_io.hpp"
#include "../src/ui/canvas/canvas_brush_drag_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/input_preferences_page.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QStandardPaths>
#include <QTabletEvent>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 720;
constexpr int kTestWindowHeight = 620;
constexpr double kEps = 1e-9;
// Ponto de partida conhecido: os parâmetros do pincel persistem entre execuções.
constexpr double kStartSize = 40.0;
constexpr double kStartDensity = 0.5;
// Limites do tamanho do pincel (os mesmos das teclas `[`/`]`).
constexpr double kMinSize = 0.5;
constexpr double kMaxSize = 5000.0;
constexpr int kTwoSizeSteps = 2;
constexpr int kDensityDragPx = 40;
constexpr int kFarDragPx = 4000;   // bem além de qualquer limite
constexpr double kPenPressure = 0.8;
constexpr Qt::KeyboardModifiers kCtrlAlt = Qt::ControlModifier | Qt::AltModifier;
// Trecho v2 do anexo (flags + reserva + CRC) e posição da versão no cabeçalho (logo após o magic).
constexpr size_t kChunkTailBytes = 8;
constexpr size_t kChunkVersionOffset = sizeof(kInputChunkMagic);

// Teste 1 — o sentido dos eixos vai e volta no anexo; um anexo v1 (sem o trecho novo) ainda é lido,
// com os sentidos de fábrica; trecho corrompido não é aceito.
void TestChunk() {
    std::cout << "[1] settings.bin: sentidos do arraste (v2) e leitura do v1..." << std::endl;
    const InputSettings defaults;
    assert(!defaults.brush_drag.down_grows_size && !defaults.brush_drag.left_raises_density);

    InputSettings custom;
    custom.brush_drag = BrushDragSettings{true, false};
    custom.modifiers[static_cast<size_t>(ModifierFunction::StraightLine)] = ModifierKey::None;
    assert(custom != defaults && IsValidInputSettings(custom));

    std::ostringstream out;
    UserSettingsInputIO::Write(out, custom);
    const std::string bytes = out.str();
    const auto* data = reinterpret_cast<const uint8_t*>(bytes.data());
    assert(UserSettingsInputIO::ChunkBytes(data, bytes.size()) == bytes.size());
    InputSettings read;
    assert(UserSettingsInputIO::Read(data, bytes.size(), read) && read == custom);

    // Só o sentido mudou: ainda assim é gravado.
    InputSettings only_drag;
    only_drag.brush_drag = BrushDragSettings{false, true};
    std::ostringstream drag_out;
    UserSettingsInputIO::Write(drag_out, only_drag);
    const std::string drag_bytes = drag_out.str();
    InputSettings drag_read;
    assert(UserSettingsInputIO::Read(reinterpret_cast<const uint8_t*>(drag_bytes.data()), drag_bytes.size(),
                                     drag_read));
    assert(drag_read == only_drag);

    // Anexo v1: as mesmas tabelas, sem o trecho novo e com a versão 1 no cabeçalho.
    std::string v1 = bytes.substr(0, bytes.size() - kChunkTailBytes);
    const uint32_t version_one = 1;
    std::memcpy(v1.data() + kChunkVersionOffset, &version_one, sizeof(version_one));
    const auto* v1_data = reinterpret_cast<const uint8_t*>(v1.data());
    assert(UserSettingsInputIO::ChunkBytes(v1_data, v1.size()) == v1.size());
    InputSettings v1_read;
    assert(UserSettingsInputIO::Read(v1_data, v1.size(), v1_read));
    assert(v1_read.modifiers == custom.modifiers && v1_read.brush_drag == BrushDragSettings{});

    std::string corrupt = bytes;
    corrupt[corrupt.size() - kChunkTailBytes] ^= 0x7F;   // flags do trecho novo
    InputSettings untouched;
    assert(!UserSettingsInputIO::Read(reinterpret_cast<const uint8_t*>(corrupt.data()), corrupt.size(),
                                      untouched));
    assert(untouched == InputSettings{});

    // Pelo arquivo inteiro de preferências.
    const std::string path = "/tmp/opencode/test_brush_drag_settings.bin";
    UserSettings settings;
    settings.input = custom;
    assert(UserSettingsIO::Save(path, settings));
    UserSettings back;
    assert(UserSettingsIO::Load(path, back) && back.input == custom);
}

void Activate(QComboBox* combo, int index) {
    combo->setCurrentIndex(index);
    emit combo->activated(index);
}

// Teste 2 — página das Preferências: um combo por eixo, restaurar volta ao padrão.
void TestPreferencesPage() {
    std::cout << "[2] pagina Teclas e caneta: sentido de cada eixo..." << std::endl;
    InputPreferencesPage page{InputSettings{}};
    assert(page.BrushDragSizeCombo()->currentText() == QStringLiteral("Para cima"));
    assert(page.BrushDragDensityCombo()->currentText() == QStringLiteral("Para a direita"));

    Activate(page.BrushDragSizeCombo(), 1);
    assert(page.Edited().brush_drag.down_grows_size && !page.Edited().brush_drag.left_raises_density);
    Activate(page.BrushDragDensityCombo(), 1);
    assert(page.Edited().brush_drag == (BrushDragSettings{true, true}));

    page.SetBrushDrag(BrushDragSettings{false, true});
    assert(page.BrushDragSizeCombo()->currentText() == QStringLiteral("Para cima"));
    assert(page.BrushDragDensityCombo()->currentText() == QStringLiteral("Para a esquerda"));

    page.SetSettings(InputSettings{});
    assert(page.Edited() == InputSettings{});
    assert(page.BrushDragDensityCombo()->currentText() == QStringLiteral("Para a direita"));
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    BrushEngine& engine;
    QPointingDevice pen{"Caneta", 301, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3};
    QPoint origin;   // onde os arrastes começam: o centro do canvas (px de tela)
    BrushParams original;

    Window() : canvas(*InitWindow(main).GetCanvasWidget()), engine(main.GetBrushEngine()) {
        origin = canvas.rect().center();
        original = engine.Params();
        ResetBrush();
    }

    // Os parâmetros do pincel persistem entre execuções e outros testes pintam com eles: a caneta
    // volta a ser a que era.
    ~Window() {
        main.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        QApplication::processEvents();
        engine.SetParams(original);
        main.GetToolPanelWidget()->SetBrushParams(original);
        main.SettingsStore().ResetToDefaults();
    }

    static StartMain& InitWindow(StartMain& window) {
        window.SettingsStore().ResetToDefaults();
        window.resize(kTestWindowWidth, kTestWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();
        window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        QApplication::processEvents();
        return window;
    }

    void ResetBrush() {
        BrushParams params = engine.Params();
        params.size = kStartSize;
        params.density = kStartDensity;
        engine.SetParams(params);
    }

    void Apply(const InputSettings& input) {
        UserSettings settings = main.SettingsStore().Settings();
        settings.input = input;
        main.SettingsStore().SetSettings(settings);
        QApplication::processEvents();
        assert(canvas.GetInputSettings() == input);
    }

    void Mouse(QEvent::Type type, QPoint at, Qt::KeyboardModifiers mods) {
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, QPointF(at), QPointF(at), Qt::LeftButton, held, mods);
        QApplication::sendEvent(&canvas, &ev);
    }

    // Aperta em `origin`, arrasta `delta` px de tela e solta.
    void Drag(QPoint delta, Qt::KeyboardModifiers mods = kCtrlAlt) {
        Mouse(QEvent::MouseButtonPress, origin, mods);
        Mouse(QEvent::MouseMove, origin + delta, mods);
        Mouse(QEvent::MouseButtonRelease, origin + delta, mods);
        QApplication::processEvents();
    }

    void Key(int key) {
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &press);
        QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &release);
        QApplication::processEvents();
    }

    void PenDrag(QPoint delta, Qt::KeyboardModifiers mods) {
        const QEvent::Type types[] = {QEvent::TabletPress, QEvent::TabletMove, QEvent::TabletRelease};
        const QPoint points[] = {origin, origin + delta, origin + delta};
        for (int i = 0; i < 3; ++i) {
            const bool release = types[i] == QEvent::TabletRelease;
            QTabletEvent ev(types[i], &pen, QPointF(points[i]), QPointF(points[i]), release ? 0.0 : kPenPressure,
                            0.0f, 0.0f, 0.0f, 0.0, 0.0f, mods, Qt::LeftButton,
                            release ? Qt::NoButton : Qt::LeftButton);
            QApplication::sendEvent(&canvas, &ev);
        }
        QApplication::processEvents();
    }

    [[nodiscard]] double Size() const { return engine.Params().size; }
    [[nodiscard]] double Density() const { return engine.Params().density; }
    uint64_t Hash() { return TestHash::HashCanvasPixels(*canvas.GetCanvas()); }
};

// Px de tela que valem `steps` passos de `]` (ou `px` de densidade), já com a folga do eixo.
int SizeDragPx(int steps) {
    return kBrushDragDeadZonePx + static_cast<int>(steps * kBrushDragPxPerSizeStep);
}

// Teste 3 — o arraste na janela real, com mouse: eixo certo, ritmo das teclas, anel preso, limites.
void TestDragChangesOnlyTheDraggedAxis() {
    std::cout << "[3] Ctrl+Alt + arrastar: vertical = tamanho, horizontal = densidade..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();

    // Referência: dois toques de `]` a partir do mesmo tamanho.
    w.Key(Qt::Key_BracketRight);
    w.Key(Qt::Key_BracketRight);
    const double two_steps_up = w.Size();
    assert(two_steps_up > kStartSize);
    w.ResetBrush();

    // Vertical para cima: tamanho de dois toques, densidade intacta, nada pintado, painel acompanha.
    w.Drag(QPoint(0, -SizeDragPx(kTwoSizeSteps)));
    assert(std::abs(w.Size() - two_steps_up) < kEps);
    assert(w.Density() == kStartDensity);
    assert(w.Hash() == blank);
    assert(std::abs(w.main.GetToolPanelWidget()->CurrentParams().size - two_steps_up) < kEps);

    // O anel fica preso no ponto inicial; voltar a ele no mesmo arraste devolve o tamanho inicial.
    w.ResetBrush();
    w.Mouse(QEvent::MouseButtonPress, w.origin, kCtrlAlt);
    w.Mouse(QEvent::MouseMove, w.origin + QPoint(0, -SizeDragPx(kTwoSizeSteps)), kCtrlAlt);
    assert(w.Size() > kStartSize);
    const Vec2 anchor = w.canvas.MapScreenToCanvas(w.origin);
    const Vec2 ring = CanvasBrushDragHandler::RingCenter(w.canvas);
    assert(std::abs(ring.x - anchor.x) < kEps && std::abs(ring.y - anchor.y) < kEps);
    w.Mouse(QEvent::MouseMove, w.origin, kCtrlAlt);
    assert(w.Size() == kStartSize);
    w.Mouse(QEvent::MouseButtonRelease, w.origin, kCtrlAlt);

    // Horizontal para a direita: densidade sobe, tamanho intacto.
    w.ResetBrush();
    w.Drag(QPoint(kBrushDragDeadZonePx + kDensityDragPx, 0));
    assert(std::abs(w.Density() - (kStartDensity + kDensityDragPx * kBrushDragDensityPerPx)) < kEps);
    assert(w.Size() == kStartSize);

    // Dentro da folga nada muda; tremer na horizontal durante um arraste vertical não mexe na densidade.
    w.ResetBrush();
    w.Drag(QPoint(kBrushDragDeadZonePx, -kBrushDragDeadZonePx));
    assert(w.Size() == kStartSize && w.Density() == kStartDensity);
    w.Drag(QPoint(-kBrushDragDeadZonePx, SizeDragPx(kTwoSizeSteps)));
    assert(w.Size() < kStartSize && w.Density() == kStartDensity);
    assert(std::abs(w.Size() - kStartSize * kStartSize / two_steps_up) < kEps);   // o inverso de subir

    // Limites do tamanho e da densidade.
    w.Drag(QPoint(0, -kFarDragPx));
    assert(w.Size() == kMaxSize);
    w.Drag(QPoint(0, kFarDragPx));
    assert(w.Size() == kMinSize);
    w.Drag(QPoint(kFarDragPx, 0));
    assert(w.Density() == 1.0);
    w.Drag(QPoint(-kFarDragPx, 0));
    assert(w.Density() > 0.0 && w.Density() < kStartDensity);   // nunca zera: o pincel sumiria
    assert(w.Hash() == blank);
}

// Teste 4 — a preferência inverte o sentido de cada eixo; Alt sozinho continua pegando cor; fora do
// pincel o Ctrl+Alt não ajusta nada; a caneta faz o mesmo arraste.
void TestDirectionsEyedropperAndPen() {
    std::cout << "[4] sentido invertido, Alt sozinho e caneta..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    w.Drag(QPoint(0, -SizeDragPx(kTwoSizeSteps)));
    const double grown = w.Size();
    assert(grown > kStartSize);

    InputSettings inverted;
    inverted.brush_drag = BrushDragSettings{true, true};
    w.Apply(inverted);
    w.ResetBrush();
    w.Drag(QPoint(0, SizeDragPx(kTwoSizeSteps)));   // agora descer aumenta
    assert(std::abs(w.Size() - grown) < kEps);
    w.ResetBrush();
    w.Drag(QPoint(0, -SizeDragPx(kTwoSizeSteps)));
    assert(w.Size() < kStartSize);
    w.ResetBrush();
    w.Drag(QPoint(-(kBrushDragDeadZonePx + kDensityDragPx), 0));   // e a esquerda aumenta a densidade
    assert(std::abs(w.Density() - (kStartDensity + kDensityDragPx * kBrushDragDensityPerPx)) < kEps);
    w.ResetBrush();
    w.Drag(QPoint(kBrushDragDeadZonePx + kDensityDragPx, 0));
    assert(w.Density() < kStartDensity);
    w.Apply(InputSettings{});

    // Alt sozinho: conta-gotas, como antes; o pincel não muda.
    int picks = 0;
    QObject::connect(&w.canvas, &CanvasWidget::colorPicked, [&picks](Color32) { ++picks; });
    w.ResetBrush();
    w.Drag(QPoint(0, -SizeDragPx(kTwoSizeSteps)), Qt::AltModifier);
    assert(picks == 1);
    assert(w.Size() == kStartSize && w.Density() == kStartDensity);

    // Ctrl+Alt arrastando não pega cor: tem prioridade sobre o conta-gotas.
    w.Drag(QPoint(0, -SizeDragPx(kTwoSizeSteps)));
    assert(picks == 1 && w.Size() > kStartSize);

    // Ferramenta sem pincel: o Ctrl+Alt não ajusta nada e o Alt segue sendo conta-gotas.
    w.main.GetToolPanelWidget()->SelectTool(ToolId::Bucket);
    QApplication::processEvents();
    w.ResetBrush();   // depois da troca: selecionar a ferramenta recarrega os parâmetros dela
    w.Drag(QPoint(0, -SizeDragPx(kTwoSizeSteps)));
    assert(picks == 2);
    assert(w.Size() == kStartSize && w.Density() == kStartDensity);
    assert(w.Hash() == blank);

    // Caneta: o mesmo arraste, sem traço.
    w.main.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    QApplication::processEvents();
    w.ResetBrush();
    w.PenDrag(QPoint(0, -SizeDragPx(kTwoSizeSteps)), kCtrlAlt);
    assert(std::abs(w.Size() - grown) < kEps);
    assert(w.Density() == kStartDensity);
    assert(w.Hash() == blank);
    w.PenDrag(QPoint(60, 0), Qt::NoModifier);   // sem as teclas a caneta pinta normalmente
    assert(w.Hash() != blank);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestChunk();
    TestPreferencesPage();
    TestDragChangesOnlyTheDraggedAxis();
    TestDirectionsEyedropperAndPen();

    std::cout << "[PASS] BrushDragUi: all 4 checks passed." << std::endl;
    return 0;
}
