// F40 — organização dos pincéis por sub-ferramenta (tópico) e tags: persistência no `.drawbrush`,
// compatibilidade com arquivo antigo, filtro/busca da paleta e campos do editor. Não muda pixels.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/io/brush_file.hpp"
#include "../src/ui/brush/brush_editor_dialog.hpp"
#include "../src/ui/brush/brush_palette_filter.hpp"
#include "../src/ui/brush/brush_palette_widget.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"

#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

// O `accept()` é protegido no diálogo; o teste o expõe para salvar sem abrir a janela.
struct TestableEditor : BrushEditorDialog {
    using BrushEditorDialog::BrushEditorDialog;
    using BrushEditorDialog::accept;
};

int PresetIndex(const std::string& id) {
    const auto& presets = BrushManager::Instance().Presets();
    for (std::size_t i = 0; i < presets.size(); ++i) {
        if (presets[i].id == id) {
            return static_cast<int>(i);
        }
    }
    assert(false && "preset não encontrado");
    return -1;
}

void TestTagParsing() {
    std::cout << "[1] tags: trim, vazias, repetidas e teto\n";
    const auto tags = ParseBrushTags(" a, b ,, A,  c  ");
    assert(tags.size() == 4);
    assert(tags[0] == "a" && tags[1] == "b" && tags[2] == "A" && tags[3] == "c");
    assert(JoinBrushTags(tags) == "a, b, A, c");

    // Mais de 32 caracteres é descartada; acima de 16 tags o resto sai.
    std::string many;
    for (int i = 0; i < 20; ++i) {
        many += "t" + std::to_string(i) + ",";
    }
    many += std::string(kBrushTagMaxChars + 1, 'x');
    const auto capped = ParseBrushTags(many);
    assert(capped.size() == kBrushPresetMaxTags);
    for (const std::string& tag : capped) {
        assert(tag.size() <= kBrushTagMaxChars);
    }
}

void TestJsonRoundTripAndLegacy() {
    std::cout << "[2] JSON: tópico e tags voltam; arquivo antigo vira Brush\n";
    BrushPreset preset;
    preset.id = "user_topic_test";
    preset.name = "Caneta de Teste";
    preset.is_builtin = false;
    preset.tool_category = ToolCategory::Pen;
    preset.tags = {"traço", "fina"};

    const std::string json = BrushPresetsJson({preset});
    std::vector<BrushPreset> parsed;
    assert(ParseBrushPresetsJson(json, parsed));
    assert(parsed.size() == 1);
    assert(parsed[0].tool_category == ToolCategory::Pen);
    assert(parsed[0].tags == preset.tags);

    // Formato de antes da F40: sem tool_category nem tags.
    std::vector<BrushPreset> legacy;
    assert(ParseBrushPresetsJson(
        R"([{"id": "antigo", "name": "Antigo", "category": "Custom", "tip_path": ""}])", legacy));
    assert(legacy.size() == 1);
    assert(legacy[0].tool_category == ToolCategory::Brush);
    assert(legacy[0].tags.empty());

    // Id de armazenamento desconhecido também cai em Brush.
    assert(ParseToolCategoryStorageId("nao-existe") == ToolCategory::Brush);
    assert(ParseToolCategoryStorageId(ToolCategoryStorageId(ToolCategory::Eraser)) ==
           ToolCategory::Eraser);
}

void TestDrawBrushFileRoundTrip() {
    std::cout << "[3] .drawbrush: tópico e tags sobrevivem ao arquivo de um pincel\n";
    BrushPreset preset;
    preset.id = "user_drawbrush_test";
    preset.name = "Borracha Teste";
    preset.is_builtin = false;
    preset.tool_category = ToolCategory::Eraser;
    preset.tags = {"macia", "fina"};

    std::vector<uint8_t> bytes;
    assert(BrushFileBytes(preset, bytes));
    BrushPreset loaded;
    assert(ParseBrushFileBytes(bytes.data(), bytes.size(), loaded));
    assert(loaded.tool_category == ToolCategory::Eraser);
    assert(loaded.tags == preset.tags);
}

void TestFilter() {
    std::cout << "[4] filtro: tópico, busca sem acento e tag\n";
    BrushPreset p;
    p.name = "Mistura Ácida";
    p.tool_category = ToolCategory::Blend;
    p.tags = {"quente", "água"};

    assert(PresetMatchesFilter(p, ToolCategory::Blend, "", ""));
    assert(!PresetMatchesFilter(p, ToolCategory::Brush, "", ""));
    assert(PresetMatchesFilter(p, ToolCategory::All, "", ""));
    assert(PresetMatchesFilter(p, ToolCategory::Blend, "acida", ""));
    assert(PresetMatchesFilter(p, ToolCategory::Blend, "", "agua"));
    assert(!PresetMatchesFilter(p, ToolCategory::Blend, "frio", ""));
    assert(!PresetMatchesFilter(p, ToolCategory::Blend, "", "fria"));
}

void TestPaletteVisibilityAndSearch() {
    std::cout << "[5] paleta: tópico, busca e tag escondem/mostram o preset\n";
    BrushPreset tagged;
    tagged.id = "user_tagged_test";
    tagged.name = "Mistura Ácida";
    tagged.is_builtin = false;
    tagged.tool_category = ToolCategory::Brush;
    tagged.tags = {"quente", "água"};
    BrushManager::Instance().AddPreset(tagged);

    const int oil = PresetIndex("builtin_oil");
    const int pen = PresetIndex("builtin_pen");
    const int tagged_idx = PresetIndex("user_tagged_test");

    BrushPaletteWidget palette;
    palette.SetCategoryFilter(ToolCategory::Pen);
    assert(palette.IsPresetVisible(pen));
    assert(!palette.IsPresetVisible(oil));

    palette.SetCategoryFilter(ToolCategory::Brush);
    auto* search = palette.findChild<QLineEdit*>(QStringLiteral("brushPaletteSearch"));
    auto* tag_filter = palette.findChild<QComboBox*>(QStringLiteral("brushPaletteTagFilter"));
    assert(search && tag_filter);

    // Regressão: a barra de busca com altura fixa de 18 px cortava o texto; o campo tem de caber
    // o tamanho natural que o tema (fonte + preenchimento) pede.
    Theme::Apply(&palette);
    palette.resize(240, 220);
    palette.show();
    QApplication::processEvents();
    // O layout pode arredondar 1 px para baixo; a altura fixa antiga (18) ficava muito abaixo.
    assert(search->height() + 1 >= search->sizeHint().height());
    assert(tag_filter->height() + 1 >= tag_filter->sizeHint().height());
    palette.hide();

    search->setText(QStringLiteral("oleo"));
    assert(palette.IsPresetVisible(oil));
    assert(!palette.IsPresetVisible(tagged_idx));

    search->clear();
    tag_filter->setCurrentIndex(tag_filter->findData(QStringLiteral("quente")));
    assert(palette.IsPresetVisible(tagged_idx));
    assert(!palette.IsPresetVisible(oil));

    tag_filter->setCurrentIndex(0);
    search->setText(QStringLiteral("acida"));
    assert(palette.IsPresetVisible(tagged_idx));
    assert(!palette.IsPresetVisible(pen));   // Caneta é outro tópico

    // Selecionar o preset pela paleta muda a categoria mostrada para a dele.
    palette.SelectPreset(tagged_idx);
    assert(palette.ActivePresetIdx() == tagged_idx);
    assert(palette.CurrentCategory() == ToolCategory::Brush);
}

void TestPanelUsesPresetTopic() {
    std::cout << "[6] painel: preset de caneta fica na categoria Caneta e a memória é separada\n";
    ToolPanelWidget panel;
    assert(panel.RestoreSelection(ToolId::Brush, "builtin_oil"));
    assert(panel.RestoreSelection(ToolId::Pen, "builtin_pen"));
    assert(panel.ActivePresetId() == "builtin_pen");
    assert(panel.ActiveCategory() == ToolCategory::Pen);

    // B volta ao pincel de antes, não ao preset de caneta.
    panel.SelectTool(ToolId::Brush);
    assert(panel.ActivePresetId() == "builtin_oil");
    assert(panel.ActiveCategory() == ToolCategory::Brush);

    // P volta à caneta de antes.
    panel.SelectTool(ToolId::Pen);
    assert(panel.ActivePresetId() == "builtin_pen");
    assert(panel.ActiveCategory() == ToolCategory::Pen);
}

void TestEraserPresetDoesNotReplaceDrawingBrush() {
    std::cout << "[7] preset de borracha: E/E volta ao pincel de antes\n";
    ToolPanelWidget panel;
    assert(panel.RestoreSelection(ToolId::Brush, "builtin_oil"));
    assert(panel.RestoreSelection(ToolId::Eraser, "builtin_eraser"));
    assert(panel.ActivePresetId() == "builtin_eraser");
    assert(panel.CurrentToolId() == ToolId::Eraser);

    panel.ToggleEraser();
    assert(panel.ActivePresetId() == "builtin_oil");
    assert(panel.CurrentToolId() == ToolId::Brush);
}

void TestEditorOrganizationFields() {
    std::cout << "[8] editor: combo de sub-ferramenta e campo de tags\n";
    BrushPreset preset;
    preset.id = "user_editor_test";
    preset.name = "Pincel Teste";
    preset.tool_category = ToolCategory::Brush;

    TestableEditor dlg(preset);
    auto* combo = dlg.findChild<QComboBox*>(QStringLiteral("comboToolCategory"));
    auto* tags = dlg.findChild<QLineEdit*>(QStringLiteral("editTags"));
    assert(combo && tags);
    assert(combo->currentData().toInt() == static_cast<int>(ToolCategory::Brush));

    const int airbrush = combo->findData(static_cast<int>(ToolCategory::Airbrush));
    assert(airbrush >= 0);
    combo->setCurrentIndex(airbrush);
    tags->setText(QStringLiteral("a, b, a, , c"));
    dlg.accept();

    assert(dlg.GetPreset().tool_category == ToolCategory::Airbrush);
    assert(dlg.GetPreset().tags == (std::vector<std::string>{"a", "b", "c"}));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("LOCALAPPDATA", temp_home.path().toUtf8());
    BrushManager::SetConfigDirectory(temp_home.path().toStdString());

    QApplication app(argc, argv);

    TestTagParsing();
    TestJsonRoundTripAndLegacy();
    TestDrawBrushFileRoundTrip();
    TestFilter();
    TestPaletteVisibilityAndSearch();
    TestPanelUsesPresetTopic();
    TestEraserPresetDoesNotReplaceDrawingBrush();
    TestEditorOrganizationFields();

    std::cout << "Organização de pincéis (tópico + tags): todos os testes passaram." << std::endl;
    return 0;
}
