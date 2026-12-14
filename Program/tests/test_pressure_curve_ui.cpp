// F49 — curva de pressão global da caneta. Aqui: o modelo (fábrica = pressão intacta, presets,
// validação), o anexo próprio no fim do settings.bin (ida e volta, depois dos recentes, corrompido),
// a página das Preferências com o campo de teste e, na StartMain real por eventos de caneta, que o
// traço recebe a pressão já ajustada (o mouse não passa pela curva).
#include "../src/brush/pressure_curve.hpp"
#include "../src/io/user_settings_io.hpp"
#include "../src/io/user_settings_pressure_io.hpp"
#include "../src/ui/brush/brush_curve_editor.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/pressure_preferences_page.hpp"
#include "../src/ui/preferences/pressure_test_pad.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabletEvent>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 720;
constexpr int kTestWindowHeight = 620;
constexpr double kLightPressure = 0.3;
constexpr double kHeavyPressure = 0.9;
constexpr double kBrushSize = 30.0;
constexpr int kStrokeSteps = 8;
constexpr int kStrokeStepPx = 12;
// Curva que entrega sempre kLightPressure: com ela, apertar forte tem de pintar como apertar leve.
const std::vector<CurvePoint> kFlatLight{{0, kLightPressure}, {1, kLightPressure}};

std::filesystem::path TempPath(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}

// Teste 1 — o modelo: a de fábrica não faz conta, os presets são válidos e vão para o lado certo,
// e a validação recusa o que o editor nunca produziria.
void TestModel() {
    std::cout << "[1] Curva: fábrica intacta, presets e validação..." << std::endl;
    const std::vector<CurvePoint> linear = DefaultPressureCurve();
    assert(IsDefaultPressureCurve(linear) && IsValidPressureCurve(linear));
    for (double p : {0.0, 1e-7, 0.1, 1.0 / 3.0, 0.5, 0.987654321, 1.0}) {
        assert(ApplyPressureCurve(linear, p) == p);   // bit a bit: os mesmos pixels de antes
    }
    const std::vector<CurvePoint> soft = PressurePresetCurve(PressurePreset::Soft);
    const std::vector<CurvePoint> firm = PressurePresetCurve(PressurePreset::Firm);
    assert(IsValidPressureCurve(soft) && IsValidPressureCurve(firm));
    assert(PressurePresetCurve(PressurePreset::Linear) == linear);
    assert(ApplyPressureCurve(soft, kLightPressure) > kLightPressure);
    assert(ApplyPressureCurve(firm, kLightPressure) < kLightPressure);
    assert(ApplyPressureCurve(soft, 1) == 1 && ApplyPressureCurve(firm, 0) == 0);
    assert(ApplyPressureCurve(kFlatLight, kHeavyPressure) == kLightPressure);

    assert(!IsValidPressureCurve({}));
    assert(!IsValidPressureCurve({{0, 0}}));
    assert(!IsValidPressureCurve({{0.1, 0}, {1, 1}}));                   // ponta fora de x = 0
    assert(!IsValidPressureCurve({{0, 0}, {0.9, 1}}));                   // ponta fora de x = 1
    assert(!IsValidPressureCurve({{0, 0}, {0.6, 0.5}, {0.4, 0.6}, {1, 1}}));   // x voltando
    assert(!IsValidPressureCurve({{0, 0}, {0.5, 1.5}, {1, 1}}));         // y fora de [0, 1]
    assert(!IsValidPressureCurve({{0, std::numeric_limits<double>::quiet_NaN()}, {1, 1}}));
    std::vector<CurvePoint> crowded;
    for (size_t i = 0; i <= kMaxCurvePoints; ++i) {
        crowded.push_back({static_cast<double>(i) / kMaxCurvePoints, 0});
    }
    assert(!IsValidPressureCurve(crowded));
}

std::vector<uint8_t> ReadAll(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Teste 2 — o anexo: fábrica não escreve nada; a curva vai e volta pelo settings.bin inteiro (atrás
// dos recentes, que agora dizem o próprio tamanho); CRC errado volta à de fábrica sem estragar o
// resto; a curva sobrevive a uma tabela de teclas inválida.
void TestChunk() {
    std::cout << "[2] settings.bin: anexo da curva depois dos recentes..." << std::endl;
    std::ostringstream nothing;
    UserSettingsPressureIO::Write(nothing, DefaultPressureCurve());
    assert(nothing.str().empty());

    UserSettings settings;
    settings.recent_files.paths = {"/tmp/a.draw", "/tmp/b ção.psd"};
    const std::filesystem::path plain_path = TempPath("draw_test_pressure_plain.bin");
    assert(UserSettingsIO::Save(plain_path.string(), settings));
    const size_t plain_bytes = ReadAll(plain_path).size();

    settings.input.pressure_curve = PressurePresetCurve(PressurePreset::Soft);
    const std::filesystem::path path = TempPath("draw_test_pressure.bin");
    assert(UserSettingsIO::Save(path.string(), settings));
    std::vector<uint8_t> bytes = ReadAll(path);
    assert(bytes.size() > plain_bytes);   // só o anexo novo foi acrescentado
    assert(std::equal(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(plain_bytes),
                      ReadAll(plain_path).begin()));

    UserSettings loaded;
    assert(UserSettingsIO::Load(path.string(), loaded));
    assert(loaded.input.pressure_curve == settings.input.pressure_curve);
    assert(loaded.recent_files == settings.recent_files);

    // Estraga um byte dos pontos: os últimos 8 bytes são CRC e reserva, antes deles vêm os y.
    constexpr size_t kInsidePointsFromEnd = 20;
    bytes[bytes.size() - kInsidePointsFromEnd] ^= 0xFF;
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    UserSettings damaged;
    assert(UserSettingsIO::Load(path.string(), damaged));
    assert(IsDefaultPressureCurve(damaged.input.pressure_curve));
    assert(damaged.recent_files == settings.recent_files);

    UserSettings bad_keys;
    bad_keys.input.modifiers.fill(ModifierKey::Shift);   // conflito: a tabela volta à de fábrica
    bad_keys.input.pressure_curve = PressurePresetCurve(PressurePreset::Firm);
    UserSettingsIO::Sanitize(bad_keys);
    assert(bad_keys.input.modifiers == InputSettings::DefaultModifiers());
    assert(bad_keys.input.pressure_curve == PressurePresetCurve(PressurePreset::Firm));

    std::filesystem::remove(plain_path);
    std::filesystem::remove(path);
}

// Teste 3 — a página: presets mudam o editor e a cópia editada; curva inválida é ignorada; o campo
// de teste risca com a curva em edição e mostra as duas pressões.
void TestPreferencesPage() {
    std::cout << "[3] Preferências: presets, editor e campo de teste..." << std::endl;
    PressurePreferencesPage page{DefaultPressureCurve()};
    page.resize(kTestWindowWidth, kTestWindowHeight);
    page.show();
    QApplication::processEvents();
    assert(IsDefaultPressureCurve(page.Edited()));

    page.PresetButton(PressurePreset::Firm)->click();
    assert(page.Edited() == PressurePresetCurve(PressurePreset::Firm));
    assert(page.CurveEditor()->Curve() == page.Edited());

    page.SetCurve({{0.2, 0}, {1, 1}});   // ponta fora de x = 0: recusada
    assert(page.Edited() == PressurePresetCurve(PressurePreset::Firm));

    page.PresetButton(PressurePreset::Soft)->click();
    PressureTestPad& pad = *page.TestPad();
    const QImage blank = pad.Image();
    pad.PenAt(QPointF(20, 60), kLightPressure, true);
    pad.PenAt(QPointF(200, 60), kLightPressure, true);
    pad.PenUp();
    assert(pad.Image() != blank);
    const int adjusted_percent =
        static_cast<int>(std::lround(ApplyPressureCurve(page.Edited(), kLightPressure) * 100));
    assert(page.ReadoutLabel()->text().contains(QStringLiteral("30%")));
    assert(page.ReadoutLabel()->text().contains(QString::number(adjusted_percent) + QStringLiteral("%")));

    page.PresetButton(PressurePreset::Linear)->click();
    assert(IsDefaultPressureCurve(page.Edited()));
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    QPointingDevice pen{"Caneta", 302, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3};
    QPoint origin;
    BrushParams original;

    Window() : canvas(*InitWindow(main).GetCanvasWidget()) {
        origin = canvas.rect().center() - QPoint(kStrokeSteps * kStrokeStepPx / 2, 0);
        original = main.GetBrushEngine().Params();
        BrushParams params = original;
        params.size = kBrushSize;
        params.min_size_ratio = 0;   // o tamanho segue a pressão do começo ao fim
        main.GetBrushEngine().SetParams(params);
    }

    ~Window() {
        main.GetBrushEngine().SetParams(original);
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

    void SetCurve(const std::vector<CurvePoint>& curve) {
        UserSettings settings = main.SettingsStore().Settings();
        settings.input.pressure_curve = curve;
        main.SettingsStore().SetSettings(settings);
        QApplication::processEvents();
        assert(canvas.GetInputSettings().pressure_curve == curve);
    }

    // Traço reto com pressão constante; devolve o hash do canvas e desfaz.
    uint64_t PenStroke(double pressure) {
        for (int i = 0; i <= kStrokeSteps + 1; ++i) {
            const QEvent::Type type = i == 0 ? QEvent::TabletPress
                                    : i > kStrokeSteps ? QEvent::TabletRelease : QEvent::TabletMove;
            const bool release = type == QEvent::TabletRelease;
            const QPointF at(origin + QPoint(std::min(i, kStrokeSteps) * kStrokeStepPx, 0));
            QTabletEvent ev(type, &pen, at, at, release ? 0.0 : pressure, 0.0f, 0.0f, 0.0f, 0.0, 0.0f,
                            Qt::NoModifier, Qt::LeftButton, release ? Qt::NoButton : Qt::LeftButton);
            QApplication::sendEvent(&canvas, &ev);
        }
        return HashAndUndo();
    }

    uint64_t MouseStroke() {
        const QPointF end(origin + QPoint(kStrokeSteps * kStrokeStepPx, 0));
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(origin), QPointF(origin), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &press);
        QMouseEvent move(QEvent::MouseMove, end, end, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, end, end, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &release);
        return HashAndUndo();
    }

    uint64_t HashAndUndo() {
        QApplication::processEvents();
        const uint64_t hash = TestHash::HashCanvasPixels(*canvas.GetCanvas());
        canvas.Undo();
        QApplication::processEvents();
        return hash;
    }
};

// Teste 4 — na janela real: com a curva de fábrica nada muda; com uma curva plana em 30%, apertar
// forte pinta igual a apertar leve (é a pressão ajustada que chega ao motor); o mouse não passa
// pela curva.
void TestCanvasUsesAdjustedPressure() {
    std::cout << "[4] Canvas: o traço da caneta recebe a pressão ajustada..." << std::endl;
    Window w;
    const uint64_t blank = TestHash::HashCanvasPixels(*w.canvas.GetCanvas());
    const uint64_t light = w.PenStroke(kLightPressure);
    const uint64_t heavy = w.PenStroke(kHeavyPressure);
    const uint64_t mouse = w.MouseStroke();
    assert(TestHash::HashCanvasPixels(*w.canvas.GetCanvas()) == blank);   // o desfazer limpou
    assert(light != blank && heavy != light);
    assert(w.PenStroke(kHeavyPressure) == heavy);   // determinístico

    w.SetCurve(kFlatLight);
    assert(w.PenStroke(kHeavyPressure) == light);
    assert(w.MouseStroke() == mouse);

    w.SetCurve(PressurePresetCurve(PressurePreset::Firm));
    assert(w.PenStroke(kLightPressure) != light);

    w.SetCurve(DefaultPressureCurve());
    assert(w.PenStroke(kHeavyPressure) == heavy);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestModel();
    TestChunk();
    TestPreferencesPage();
    TestCanvasUsesAdjustedPressure();

    std::cout << "[PASS] PressureCurveUi: all 4 checks passed." << std::endl;
    return 0;
}
