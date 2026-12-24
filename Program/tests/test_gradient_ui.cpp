// F55 — Propriedades [Gradiente] na StartMain real: a escolha vale no canvas, um passo de desfazer, a barra
// (pôr, arrastar além de outra, remover), as cores do seletor, salvar/apagar preset e a volta ao reabrir.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/gradient_bar.hpp"
#include "../src/ui/color/gradient_editor.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QComboBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr Color32 kInk{200, 30, 40, 255};
constexpr Color32 kSecond{20, 160, 60, 255};
constexpr Color32 kMiddle{10, 20, 240, 255};

void Mouse(QWidget& target, QEvent::Type type, QPointF at) {
    const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, at, target.mapToGlobal(at), Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

void Drag(QWidget& target, QPointF from, QPointF to) {
    Mouse(target, QEvent::MouseButtonPress, from);
    Mouse(target, QEvent::MouseMove, to);
    Mouse(target, QEvent::MouseButtonRelease, to);
}

void Choose(QComboBox& combo, const QString& text) {
    const int index = combo.findText(text);
    assert(index >= 0);
    combo.setCurrentIndex(index);
    emit combo.activated(index);
}

void TestWindow() {
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    window.resize(1000, 800);
    window.show();
    QApplication::processEvents();
    CanvasWidget& canvas = *window.GetCanvasWidget();
    ToolPanelWidget& panel = *window.GetToolPanelWidget();
    GradientEditor& editor = *panel.GradientOptions();
    GradientBar& bar = *editor.Bar();
    panel.SelectTool(ToolId::Pen);
    QApplication::processEvents();
    assert(!editor.isVisible());
    panel.SelectTool(ToolId::Gradient);
    QApplication::processEvents();
    assert(editor.isVisible() && editor.PresetCombo()->currentText() == "Principal → secundária");
    window.GetBrushEngine().SetActiveColor(kInk);
    canvas.SetSecondaryColor(kSecond);
    panel.SetColors(kInk, kSecond);
    canvas.ZoomReset();
    QApplication::processEvents();

    std::cout << "[1] pôr uma cor no meio e pintar: vale no canvas, um passo de desfazer" << std::endl;
    Mouse(bar, QEvent::MouseButtonPress, {bar.XForPosition(500), 10});
    Mouse(bar, QEvent::MouseButtonRelease, {bar.XForPosition(500), 10});
    assert(bar.Gradient().stops.size() == 3 && bar.Selected() == 1);
    assert(editor.PresetCombo()->currentText() == "Personalizado");
    editor.SetSelectedColor(kMiddle);
    const Layer& layer = *canvas.GetCanvas()->ActiveLayer();
    const uint64_t before = TestHash::HashCanvasPixels(*canvas.GetCanvas());
    const QPointF center = canvas.rect().center();
    const Vec2 a = canvas.MapScreenToCanvas(center - QPointF(100, 0));
    const Vec2 b = canvas.MapScreenToCanvas(center + QPointF(100, 0));
    Drag(canvas, center - QPointF(100, 0), center + QPointF(100, 0));
    const int y = static_cast<int>(a.y);
    const auto at = [&](double x) { return layer.Grid().GetPixel(static_cast<int>(x), y); };
    assert(at(a.x - 5) == kInk && at(b.x + 5) == kSecond);
    const Color32 middle = at((a.x + b.x) / 2);
    assert(std::abs(middle.b - kMiddle.b) < 6 && std::abs(middle.r - kMiddle.r) < 6);
    canvas.Undo();
    assert(TestHash::HashCanvasPixels(*canvas.GetCanvas()) == before);

    std::cout << "[1b] radial: do centro para fora, igual para todos os lados; trocar de preset não muda" << std::endl;
    Choose(*editor.TypeCombo(), "Radial");
    Choose(*editor.PresetCombo(), "Principal → secundária");
    assert(editor.Library().type == GradientType::Radial);
    const Vec2 c = canvas.MapScreenToCanvas(center);
    const double radius = b.x - c.x;
    Drag(canvas, center, center + QPointF(100, 0));
    const auto around = [&](double dx, double dy) {
        return layer.Grid().GetPixel(static_cast<int>(c.x + dx), static_cast<int>(c.y + dy));
    };
    assert(std::abs(around(0, 0).r - kInk.r) < 4 && around(-radius - 5, 0) == kSecond && around(0, radius + 5) == kSecond);
    const Color32 half = around(radius / 2, 0);
    for (const Color32 other : {around(-radius / 2, 0), around(0, radius / 2), around(0, -radius / 2)}) {
        assert(std::abs(other.r - half.r) < 5 && std::abs(other.g - half.g) < 5);
    }
    canvas.Undo();
    assert(TestHash::HashCanvasPixels(*canvas.GetCanvas()) == before);
    Mouse(bar, QEvent::MouseButtonPress, {bar.XForPosition(500), 10});
    Mouse(bar, QEvent::MouseButtonRelease, {bar.XForPosition(500), 10});

    std::cout << "[2] arrastar além da outra, opacidade, cor do seletor, remover" << std::endl;
    Drag(bar, {bar.XForPosition(500), 28}, {bar.XForPosition(1000) + 30, 28});
    assert(bar.Gradient().stops[static_cast<size_t>(bar.Selected())].position == kGradientPositionMax);
    Drag(bar, {bar.XForPosition(0), 28}, {bar.XForPosition(250), 28});
    assert(bar.Selected() == 0 && bar.Gradient().stops[0].position > 240);
    editor.OpacitySpin()->setValue(50);
    assert(editor.Library().active.stops[0].opacity == 128);
    Choose(*editor.SourceCombo(), "Própria");   // guarda a cor que o Principal tinha
    assert(editor.Library().active.stops[0].color == kInk);
    editor.RemoveButton()->click();
    assert(editor.Library().active.stops.size() == 2 && !editor.RemoveButton()->isEnabled());
    editor.RemoveSelectedStop();
    assert(editor.Library().active.stops.size() == 2);

    std::cout << "[3] salvar, trocar, apagar e nome de fábrica" << std::endl;
    assert(!editor.SaveAs("  ") && !editor.SaveAs("Metal"));
    assert(editor.SaveAs(" Meu ") && editor.PresetCombo()->currentText() == "Meu" && editor.DeleteButton()->isEnabled());
    Choose(*editor.PresetCombo(), "Metal");
    assert(editor.Library().active == FactoryGradients().back() && !editor.DeleteButton()->isEnabled());
    assert(editor.SaveAs("Meu") && editor.Library().presets.size() == 1);   // mesmo nome: por cima
    assert(editor.AddPresets(FactoryGradients()) == 0);
    assert(editor.SaveAs("Outro") && editor.Library().presets.size() == 2);
    editor.DeleteActivePreset();
    assert(editor.Library().presets.size() == 1 && editor.PresetCombo()->currentText() == "Personalizado");
    assert(window.SettingsStore().Settings().gradients == editor.Library());
}

void TestReopen() {
    std::cout << "[4] reabrir: o degradê em uso e os presets voltam" << std::endl;
    StartMain window;
    window.show();
    QApplication::processEvents();
    const GradientLibrary& library = window.GetToolPanelWidget()->GradientOptions()->Library();
    assert(library.presets.size() == 1 && library.presets[0].name == "Meu");
    assert(library.active.stops == FactoryGradients().back().stops);
    assert(library.type == GradientType::Radial);
    assert(window.GetToolPanelWidget()->GradientOptions()->TypeCombo()->currentText() == "Radial");
    window.SettingsStore().ResetToDefaults();
    assert(window.GetToolPanelWidget()->GradientOptions()->Library() == GradientLibrary{});
}

} // namespace

int main(int argc, char** argv) {
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    TestWindow();
    TestReopen();
    std::cout << "GradientUi: todos os testes passaram." << std::endl;
    return 0;
}
