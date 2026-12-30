// F65 — "Não atravessar as linhas" no painel: aparece na borracha e nos pincéis (dedo e desfoque também), fica guardada por ferramenta entre
// trocas de ferramenta e vale no traço à mão livre e na reta com Shift, num passo de desfazer.
#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/ui/canvas/canvas_shape_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSlider>
#include <QStandardPaths>
#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kWindowWidth = 900;
constexpr int kWindowHeight = 700;
constexpr double kEraserPx = 16;
constexpr int kHalfPaint = 120;   // a tinta: um quadrado em volta do centro da folha
constexpr int kWallWidth = 3;
constexpr int kGapPx = 12;        // "Fechar vãos" pedido no painel
constexpr int kHole = 6;          // a abertura na linha, no caminho da reta com Shift
constexpr Color32 kPaint(30, 30, 30, 255);
constexpr Color32 kInk(230, 40, 40, 255);
constexpr Color32 kLine(40, 90, 230, 255);

void Mouse(CanvasWidget& canvas, QEvent::Type type, Vec2 canvas_point) {
    const Vec2 s = canvas.CanvasToScreen(canvas_point, Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
    const QPointF at(s.x, s.y);
    const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent ev(type, at, at, Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent(&canvas, &ev);
}

void Drag(CanvasWidget& canvas, const std::vector<Vec2>& path) {
    for (size_t i = 0; i < path.size(); ++i) {
        Mouse(canvas, i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, path[i]);
    }
    Mouse(canvas, QEvent::MouseButtonRelease, path.back());
    QApplication::processEvents();
}

// O evento do próprio Shift traz o estado de ANTES da tecla.
void Shift(CanvasWidget& canvas, bool down) {
    QKeyEvent ev(down ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_Shift,
                 down ? Qt::NoModifier : Qt::ShiftModifier);
    QApplication::sendEvent(&canvas, &ev);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    window.activateWindow();
    QApplication::processEvents();
    CanvasWidget& canvas = *window.GetCanvasWidget();
    ToolPanelWidget& panel = *window.GetToolPanelWidget();
    canvas.ZoomReset();

    std::cout << "[1] a opcao aparece em todos os pinceis e fica guardada por ferramenta\n";
    auto* check = window.findChild<QCheckBox*>("strokeStayInArea");
    assert(check);
    auto* gap = window.findChild<QSlider*>("strokeAreaGap");
    assert(gap);
    QWidget* const options = check->parentWidget();
    const auto shown = [options](const QWidget* control) { return !options->isHidden() && control->isVisibleTo(options); };
    for (const ToolId tool : {ToolId::Smudge, ToolId::Blur}) {
        panel.SelectTool(tool);
        assert(shown(check) && !check->isChecked());
    }
    panel.SelectTool(ToolId::Pen);
    assert(shown(check) && !check->isChecked());
    panel.SelectTool(ToolId::Eraser);
    assert(shown(check) && !check->isChecked() && !shown(gap));   // o vão só com a opção ligada
    check->click();
    assert(window.GetBrushEngine().Params().stay_in_area && shown(gap) && gap->value() == 0);
    gap->setValue(kGapPx);
    assert(window.GetBrushEngine().Params().area_gap_px == kGapPx);
    panel.SelectTool(ToolId::Pen);
    assert(!window.GetBrushEngine().Params().stay_in_area);
    panel.SelectTool(ToolId::Eraser);
    assert(check->isChecked() && window.GetBrushEngine().Params().stay_in_area);
    assert(gap->value() == kGapPx && window.GetBrushEngine().Params().area_gap_px == kGapPx);

    // A tinta na camada de baixo; na de cima, uma linha em pé que divide a folha.
    Canvas& sheet = *canvas.GetCanvas();
    const int cx = sheet.Width() / 2;
    const int cy = sheet.Height() / 2;
    const LayerPtr paint = sheet.AddLayer("Tinta");
    for (int y = cy - kHalfPaint; y < cy + kHalfPaint; ++y) {
        for (int x = cx - kHalfPaint; x < cx + kHalfPaint; ++x) {
            paint->Grid().SetPixel(x, y, kPaint);
        }
    }
    const LayerPtr lines = sheet.AddLayer("Linhas");
    for (int y = 0; y < sheet.Height(); ++y) {
        for (int x = cx; x < cx + kWallWidth; ++x) {
            lines->Grid().SetPixel(x, y, kLine);
        }
    }
    for (int y = cy + 50 - kHole / 2; y < cy + 50 + kHole / 2; ++y) {
        for (int x = cx; x < cx + kWallWidth; ++x) {
            lines->Grid().SetPixel(x, y, Color32::Transparent());
        }
    }
    for (size_t i = 0; i < sheet.LayerCount(); ++i) {
        if (sheet.GetLayer(i)->Id() == paint->Id()) {
            sheet.SetActiveLayerIndex(i);
        }
    }
    BrushParams eraser = window.GetBrushEngine().Params();
    eraser.size = kEraserPx;
    window.GetBrushEngine().SetParams(eraser);
    const auto alpha = [&](int dx, int dy) { return static_cast<int>(paint->Grid().GetPixel(cx + dx, cy + dy).a); };
    const uint64_t unmarked = TestHash::HashCanvasPixels(sheet);

    std::cout << "[2] sem camada de referencia visivel: apaga normalmente e avisa\n";
    const CanvasBusyOverlay& notice = *canvas.BusyOverlay();
    for (const bool hidden_reference : {false, true}) {
        lines->SetReference(hidden_reference);
        lines->SetVisible(!hidden_reference);
        canvas.BusyOverlay()->HideBusy();
        Drag(canvas, {Vec2(cx - 80, cy), Vec2(cx + 80, cy)});
        assert(alpha(-40, 0) < 255 && alpha(40, 0) < 255);
        assert(notice.IsBusy() && notice.Tone() == BusyTone::Warning);
        canvas.Undo();
    }
    if (qEnvironmentVariableIsSet("DRAW_TEST_SHOTS")) {
        window.grab().save(qEnvironmentVariable("DRAW_TEST_SHOTS") + "/stroke_area.png");
    }
    lines->SetReference(true);
    lines->SetVisible(true);
    canvas.BusyOverlay()->HideBusy();
    assert(TestHash::HashCanvasPixels(sheet) == unmarked);
    const uint64_t before = TestHash::HashCanvasPixels(sheet);

    std::cout << "[3] a mao livre: para na linha, num passo de desfazer\n";
    const size_t steps = canvas.History().UndoSteps();
    Drag(canvas, {Vec2(cx - 80, cy), Vec2(cx - 30, cy), Vec2(cx + 30, cy), Vec2(cx + 80, cy)});
    assert(alpha(-40, 0) < 255 && alpha(40, 0) == 255);
    assert(!notice.IsBusy());   // com a linha marcada, nada a avisar
    assert(canvas.History().UndoSteps() == steps + 1);
    canvas.Undo();
    assert(TestHash::HashCanvasPixels(sheet) == before);

    std::cout << "[4] reta com Shift, passando pela abertura da linha: igual\n";
    Drag(canvas, {Vec2(cx - 80, cy + 50)});
    const size_t line_steps = canvas.History().UndoSteps();
    Shift(canvas, true);
    Drag(canvas, {Vec2(cx + 80, cy + 50)});
    Shift(canvas, false);
    assert(alpha(-40, 50) < 255 && alpha(40, 50) == 255);
    assert(canvas.History().UndoSteps() == line_steps + 1);
    canvas.Undo();
    canvas.Undo();
    assert(TestHash::HashCanvasPixels(sheet) == before);

    std::cout << "[5] caneta com a opcao: pinta so do lado em que comecou\n";
    panel.SelectTool(ToolId::Pen);
    check->click();
    BrushParams pen = window.GetBrushEngine().Params();
    assert(pen.stay_in_area && pen.area_gap_px == 0);   // o vão da caneta é dela, não o da borracha
    pen.area_gap_px = kGapPx;                            // sem ele, a área vaza pela abertura da linha
    pen.size = kEraserPx;
    window.GetBrushEngine().SetParams(pen);
    window.GetBrushEngine().SetActiveColor(kInk);
    const auto color = [&](int dx, int dy) { return paint->Grid().GetPixel(cx + dx, cy + dy); };
    Drag(canvas, {Vec2(cx - 80, cy), Vec2(cx - 30, cy), Vec2(cx + 30, cy), Vec2(cx + 80, cy)});
    assert(!(color(-40, 0) == kPaint) && color(40, 0) == kPaint);
    canvas.Undo();
    assert(TestHash::HashCanvasPixels(sheet) == before);

    std::cout << "[6] Formas ignora a opcao: a forma sai inteira, e o pincel continua com ela\n";
    panel.SelectTool(ToolId::Shape);
    BrushParams outline = window.GetBrushEngine().Params();
    outline.stay_in_area = true;
    outline.size = kEraserPx;
    window.GetBrushEngine().SetParams(outline);
    CanvasShapeHandler::SetSettings(canvas, {ShapeKind::Rectangle, ShapePaint::Outline, false});
    Drag(canvas, {Vec2(cx - 60, cy - 40), Vec2(cx, cy), Vec2(cx + 60, cy + 40)});
    assert(!(color(-60, 0) == kPaint) && !(color(60, 0) == kPaint));
    assert(window.GetBrushEngine().Params().stay_in_area);
    canvas.Undo();
    panel.SelectTool(ToolId::Pen);
    check->setChecked(false);
    panel.SelectTool(ToolId::Eraser);

    gap->setValue(0);
    check->click();   // a escolha é lembrada entre execuções: volta ao de fábrica
    panel.SelectTool(ToolId::Pen);
    window.SettingsStore().ResetToDefaults();
    std::cout << "OK\n";
    return 0;
}
