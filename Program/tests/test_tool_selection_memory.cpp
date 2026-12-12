// Atalhos de categoria (B, P, E) e botões da faixa voltam ao último item usado na categoria.
// Regressão: depois de escolher um pincel e alternar com E, apertar B resetava para o pincel
// genérico e o E/E seguinte não recuperava o pincel anterior.
#include "../src/ui/tool_panels/tool_panel_widget.hpp"

#include <QApplication>
#include <QTemporaryDir>
#include <QToolButton>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr const char* kOilPresetId = "builtin_oil";

void TestEraserToggleReturnsToPreset() {
    ToolPanelWidget panel;
    assert(panel.RestoreSelection(ToolId::Brush, kOilPresetId));
    assert(panel.ActivePresetId() == kOilPresetId);

    panel.ToggleEraser();
    assert(panel.CurrentToolId() == ToolId::Eraser);

    panel.ToggleEraser();
    assert(panel.CurrentToolId() == ToolId::Brush);
    assert(panel.ActivePresetId() == kOilPresetId);
}

void TestBrushShortcutRestoresLastPreset() {
    ToolPanelWidget panel;
    assert(panel.RestoreSelection(ToolId::Brush, kOilPresetId));

    panel.ToggleEraser();
    panel.ToggleEraser();
    assert(panel.ActivePresetId() == kOilPresetId);

    // B (ferramenta padrão da categoria Pincel) volta ao último pincel, não ao genérico.
    panel.SelectTool(ToolId::Brush);
    assert(panel.CurrentToolId() == ToolId::Brush);
    assert(panel.ActivePresetId() == kOilPresetId);

    // E/E depois do B continua devolvendo o mesmo pincel.
    panel.ToggleEraser();
    panel.ToggleEraser();
    assert(panel.CurrentToolId() == ToolId::Brush);
    assert(panel.ActivePresetId() == kOilPresetId);
}

void TestCategoryKeepsLastTool() {
    ToolPanelWidget panel;

    panel.SelectTool(ToolId::Water);
    panel.SelectTool(ToolId::Brush);   // atalho B
    assert(panel.CurrentToolId() == ToolId::Water);

    panel.SelectTool(ToolId::BinaryPen);
    panel.SelectTool(ToolId::Pen);     // atalho P
    assert(panel.CurrentToolId() == ToolId::BinaryPen);

    // Categoria ainda sem memória usa a ferramenta padrão.
    panel.SelectTool(ToolId::Airbrush);
    assert(panel.CurrentToolId() == ToolId::Airbrush);
}

void TestStripButtonRestoresLastBrush() {
    ToolPanelWidget panel;
    auto* strip = panel.GetToolStrip();
    assert(strip);

    QToolButton* brush_button = nullptr;
    for (auto* button : strip->findChildren<QToolButton*>()) {
        if (button->toolTip().contains("[B]")) {
            brush_button = button;
        }
    }
    assert(brush_button);

    assert(panel.RestoreSelection(ToolId::Brush, kOilPresetId));
    panel.SelectTool(ToolId::Marker);   // sai da categoria Pincel
    assert(panel.CurrentToolId() == ToolId::Marker);

    // O botão da faixa emite a ferramenta antes do filtro: volta ao preset, não ao genérico.
    brush_button->click();
    assert(panel.CurrentToolId() == ToolId::Brush);
    assert(panel.ActivePresetId() == kOilPresetId);
}

void TestExplicitRestoreIgnoresCategoryMemory() {
    ToolPanelWidget panel;
    assert(panel.RestoreSelection(ToolId::Brush, kOilPresetId));

    // Restauração de sessão é exata, mesmo com memória de categoria preenchida.
    panel.RestoreSelection(ToolId::Brush, "");
    assert(panel.CurrentToolId() == ToolId::Brush);
    assert(panel.ActivePresetId().empty());
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());

    QApplication app(argc, argv);

    TestEraserToggleReturnsToPreset();
    TestBrushShortcutRestoresLastPreset();
    TestCategoryKeepsLastTool();
    TestStripButtonRestoresLastBrush();
    TestExplicitRestoreIgnoresCategoryMemory();

    std::cout << "Memória de seleção por categoria: todos os testes passaram." << std::endl;
    return 0;
}
