// F40 — organização dos pincéis por sub-ferramenta (tópico) e tags: persistência no `.drawbrush`,
// compatibilidade com arquivo antigo, filtro/busca da paleta e campos do editor. Não muda pixels.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/io/brush_file.hpp"
#include "../src/ui/brush/brush_cell_widget.hpp"
#include "../src/ui/brush/brush_editor_dialog.hpp"
#include "../src/ui/brush/brush_icon_factory.hpp"
#include "../src/ui/brush/brush_icon_options.hpp"
#include "../src/ui/brush/brush_palette_filter.hpp"
#include "../src/ui/brush/brush_palette_widget.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/brush/brush_preset_drag.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_strip_widget.hpp"

#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QToolButton>
#include <QFont>
#include <QFontMetrics>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QImage>
#include <QMimeData>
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
    preset.icon_key = "eraser";

    const std::string json = BrushPresetsJson({preset});
    std::vector<BrushPreset> parsed;
    assert(ParseBrushPresetsJson(json, parsed));
    assert(parsed.size() == 1);
    assert(parsed[0].tool_category == ToolCategory::Pen);
    assert(parsed[0].tags == preset.tags);
    assert(parsed[0].icon_key == "eraser");

    // Formato de antes da F40: sem tool_category nem tags.
    std::vector<BrushPreset> legacy;
    assert(ParseBrushPresetsJson(
        R"([{"id": "antigo", "name": "Antigo", "category": "Custom", "tip_path": ""}])", legacy));
    assert(legacy.size() == 1);
    assert(legacy[0].tool_category == ToolCategory::Brush);
    assert(legacy[0].tags.empty());
    assert(legacy[0].icon_key.empty());   // F34b: sem ícone = amostra do traço

    // Chave absurda num arquivo não confiável volta ao padrão (não aloca texto sem limite).
    const std::string huge = R"([{"id":"x","icon_key":")" +
                             std::string(kBrushIconKeyMaxChars + 1, 'z') + R"("}])";
    std::vector<BrushPreset> capped;
    assert(ParseBrushPresetsJson(huge, capped));
    assert(capped.size() == 1 && capped[0].icon_key.empty());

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
    preset.icon_key = "water";

    std::vector<uint8_t> bytes;
    assert(BrushFileBytes(preset, bytes));
    BrushPreset loaded;
    assert(ParseBrushFileBytes(bytes.data(), bytes.size(), loaded));
    assert(loaded.tool_category == ToolCategory::Eraser);
    assert(loaded.tags == preset.tags);
    assert(loaded.icon_key == "water");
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

// F34d: nome inteiro quando cabe; em 2 linhas na célula alta; "…" só no que não couber.
void TestCellLabelLines() {
    QFont font = QApplication::font();
    font.setPointSize(7);
    const QFontMetrics metrics(font);
    const QString name = QStringLiteral("Renda (Fita) Grossa Macia");
    const int one_line_height = 2 + metrics.height();
    const int two_line_height = 2 + metrics.lineSpacing() + metrics.height() + 1 + 16;

    // Largura de sobra: uma linha, inteiro.
    const int wide = metrics.horizontalAdvance(name) + 40;
    assert(BrushCellLabelLines(metrics, name, wide, one_line_height) == QStringList{name});
    assert(BrushCellLabelLines(metrics, name, wide, two_line_height) == QStringList{name});

    // Estreita e baixa: uma linha cortada com "…".
    const int narrow = metrics.horizontalAdvance(QStringLiteral("Renda (Fita)")) + 10;
    const QStringList short_cell = BrushCellLabelLines(metrics, name, narrow, one_line_height);
    assert(short_cell.size() == 1);
    assert(short_cell.front().endsWith(QChar(0x2026)));

    // Estreita e alta: quebra na palavra; a 2ª linha tem o resto (inteiro, se couber).
    const QStringList tall = BrushCellLabelLines(metrics, name, narrow, two_line_height);
    assert(tall.size() == 2);
    assert(tall.at(0) == QStringLiteral("Renda (Fita)"));
    assert(name.startsWith(tall.at(0)));
    assert(tall.at(1) == QStringLiteral("Grossa Macia") || tall.at(1).endsWith(QChar(0x2026)));
    for (const QString& line : tall) {
        assert(metrics.horizontalAdvance(line) <= narrow - 6);
    }

    // Uma palavra só, maior que a célula: quebra por caractere em vez de perder a 2ª linha.
    const QString word = QStringLiteral("Supercalifragilistico");
    const int tiny = metrics.horizontalAdvance(word.left(6)) + 7;
    const QStringList split = BrushCellLabelLines(metrics, word, tiny, two_line_height);
    assert(split.size() == 2);
    assert(!split.at(0).isEmpty() && word.startsWith(split.at(0)));
}

void TestPresetIconChoice() {
    std::cout << "[11] F34b: ícone de identificação no editor e na paleta\n";
    BrushPreset preset;
    preset.id = "user_icon_test";
    preset.name = "Pincel com Ícone";
    preset.tool_category = ToolCategory::Brush;

    TestableEditor dlg(preset);
    auto* combo = dlg.findChild<QComboBox*>(QStringLiteral("comboIcon"));
    assert(combo);
    assert(combo->currentData().toString().isEmpty());   // vazio = amostra do traço
    const int eraser_idx = combo->findData(QStringLiteral("eraser"));
    assert(eraser_idx >= 0);
    combo->setCurrentIndex(eraser_idx);
    dlg.accept();
    assert(dlg.GetPreset().icon_key == "eraser");

    const QImage chosen = BrushIconFactory::GetPresetIcon(dlg.GetPreset()).pixmap(14, 14).toImage();
    const QImage eraser = BrushIconFactory::GetIcon(ToolId::Eraser, 14).pixmap(14, 14).toImage();
    assert(!chosen.isNull() && chosen == eraser);

    // Sem chave ou com chave desconhecida, a célula volta à amostra do traço.
    assert(!PresetIconTool("").has_value());
    assert(!PresetIconTool("nao-existe").has_value());
    BrushPreset plain = dlg.GetPreset();
    plain.icon_key.clear();
    const QImage sample = BrushIconFactory::GetPresetIcon(plain).pixmap(14, 14).toImage();
    assert(!sample.isNull() && sample != eraser);

    // F34b: imagem própria importada. Os bytes vão no chunk ICON do `.drawbrush` (não no META) e
    // a paleta desenha a imagem no lugar da amostra do traço.
    QImage art(8, 8, QImage::Format_ARGB32);
    art.fill(QColor(210, 80, 40));
    QByteArray png;
    QBuffer buffer(&png);
    assert(buffer.open(QIODevice::WriteOnly));
    assert(art.save(&buffer, "PNG"));
    const std::vector<uint8_t> icon_bytes(png.begin(), png.end());
    assert(BrushIconFactory::IsPresetImageValid(icon_bytes));
    assert(!BrushIconFactory::IsPresetImageValid(std::vector<uint8_t>{1, 2, 3}));

    BrushPreset custom;
    custom.id = "user_custom_icon";
    custom.name = "Pincel com Imagem";
    custom.icon_image = icon_bytes;
    std::vector<uint8_t> custom_file;
    assert(BrushFileBytes(custom, custom_file));
    BrushPreset reloaded;
    assert(ParseBrushFileBytes(custom_file.data(), custom_file.size(), reloaded));
    assert(reloaded.icon_image == icon_bytes);
    assert(reloaded.icon_key.empty());
    const QImage custom_icon = BrushIconFactory::GetPresetIcon(reloaded).pixmap(14, 14).toImage();
    assert(!custom_icon.isNull() && custom_icon != sample);

    // A chave do tema tem prioridade se as duas vierem preenchidas no arquivo.
    reloaded.icon_key = "eraser";
    assert(BrushIconFactory::GetPresetIcon(reloaded).pixmap(14, 14).toImage() == eraser);

    // O editor abre já em "Imagem importada" e salvar mantém os bytes.
    TestableEditor image_dlg(custom);
    auto* image_combo = image_dlg.findChild<QComboBox*>(QStringLiteral("comboIcon"));
    assert(image_combo);
    assert(image_combo->currentData().toString() == QStringLiteral("@image"));
    image_dlg.accept();
    assert(image_dlg.GetPreset().icon_image == icon_bytes);
    assert(image_dlg.GetPreset().icon_key.empty());

    // Acima do teto o arquivo é recusado, em vez de guardar a imagem truncada em silêncio.
    custom.icon_image.assign(kBrushPresetMaxIconBytes + 1, 0);
    assert(!BrushFileBytes(custom, custom_file));
}

// F34a: o drop é enviado como evento sintético (QDrag::exec() abre um loop modal). O MIME leva o
// id estável, e a reconstrução da grade é diferida pelo widget para fora do evento.
void SendPresetDrop(QWidget* target, const QPoint& at, const QString& preset_id) {
    QMimeData mime;
    mime.setData(QString::fromLatin1(kBrushPresetIdMime), preset_id.toUtf8());
    QDragEnterEvent enter(QPointF(at), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enter);
    assert(enter.isAccepted());
    QDropEvent drop(QPointF(at), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &drop);
    assert(drop.isAccepted());
    QApplication::processEvents();
}

void TestDropOnToolStrip() {
    std::cout << "[9] F34a: soltar um preset na faixa muda a sub-ferramenta dele\n";
    auto& manager = BrushManager::Instance();
    // Preset customizado: os embutidos não são gravados em disco (limitação que o editor já tem).
    const int moved = PresetIndex("user_tagged_test");
    assert(manager.GetPreset(moved)->tool_category == ToolCategory::Brush);

    ToolPanelWidget panel;
    panel.resize(600, 800);
    panel.show();
    QApplication::processEvents();
    auto* strip = panel.findChild<ToolStripWidget*>();
    assert(strip);
    QToolButton* eraser = nullptr;
    for (QToolButton* button : strip->findChildren<QToolButton*>()) {
        if (button->toolTip().contains(QStringLiteral("Borracha"))) {
            eraser = button;
            break;
        }
    }
    assert(eraser && eraser->isVisible());

    SendPresetDrop(strip, eraser->geometry().center(),
                   QString::fromStdString(manager.Presets()[moved].id));
    assert(manager.GetPreset(moved)->tool_category == ToolCategory::Eraser);
    auto* palette = panel.findChild<BrushPaletteWidget*>();
    assert(palette && palette->CurrentCategory() == ToolCategory::Eraser);
    assert(palette->IsPresetVisible(moved));

    // Sobrevive a reabrir o programa: o tópico vai no META do .drawbrush.
    manager.LoadFromDisk();
    assert(manager.GetPreset(PresetIndex("user_tagged_test"))->tool_category == ToolCategory::Eraser);

    // Um botão que não hospeda presets (Navegação) recusa o drop.
    QToolButton* navigation = nullptr;
    for (QToolButton* button : strip->findChildren<QToolButton*>()) {
        if (button->toolTip().contains(QStringLiteral("Navegação"))) {
            navigation = button;
            break;
        }
    }
    assert(navigation && navigation->isVisible());
    QMimeData rejected;
    rejected.setData(QString::fromLatin1(kBrushPresetIdMime),
                     QString::fromStdString(manager.Presets()[PresetIndex("user_tagged_test")].id).toUtf8());
    QDragEnterEvent refuse(QPointF(navigation->geometry().center()), Qt::MoveAction,
                           &rejected, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(strip, &refuse);
    assert(!refuse.isAccepted());
    assert(manager.GetPreset(PresetIndex("user_tagged_test"))->tool_category == ToolCategory::Eraser);

    BrushPreset restored = *manager.GetPreset(PresetIndex("user_tagged_test"));
    restored.tool_category = ToolCategory::Brush;
    assert(manager.UpdatePreset(PresetIndex("user_tagged_test"), restored));
    panel.hide();
}

void TestReorderInSubTool() {
    std::cout << "[10] F34a: soltar sobre outra célula reordena dentro do tópico\n";
    BrushPreset a;
    a.id = "user_reorder_a";
    a.name = "Reorder A";
    a.is_builtin = false;
    a.tool_category = ToolCategory::Brush;
    BrushPreset b = a;
    b.id = "user_reorder_b";
    b.name = "Reorder B";
    auto& manager = BrushManager::Instance();
    manager.AddPreset(a);
    manager.AddPreset(b);
    const int idx_a = PresetIndex("user_reorder_a");
    const int idx_b = PresetIndex("user_reorder_b");
    assert(idx_a < idx_b);

    BrushPaletteWidget palette;
    palette.SetCategoryFilter(ToolCategory::Brush);
    palette.resize(240, 400);
    palette.show();
    QApplication::processEvents();
    BrushCellWidget* cell_b = nullptr;
    for (BrushCellWidget* cell : palette.findChildren<BrushCellWidget*>()) {
        if (cell->GetPresetIdx() == idx_b) {
            cell_b = cell;
            break;
        }
    }
    assert(cell_b);

    // Metade direita da célula: colar depois de B.
    const QPoint at(cell_b->width() * 3 / 4, cell_b->height() / 2);
    SendPresetDrop(cell_b, at, QStringLiteral("user_reorder_a"));
    assert(PresetIndex("user_reorder_b") < PresetIndex("user_reorder_a"));
    assert(palette.IsPresetVisible(PresetIndex("user_reorder_a")));
    // A ordem vai em palette_order.json: sobrevive a reabrir o programa.
    manager.LoadFromDisk();
    assert(PresetIndex("user_reorder_b") < PresetIndex("user_reorder_a"));

    // Reordenação não cruza tópicos: um preset de Brush não vai para a frente de um de Caneta.
    const int pen_idx = PresetIndex("builtin_pen");
    const int a_after = PresetIndex("user_reorder_a");
    palette.SetCategoryFilter(ToolCategory::All);
    QApplication::processEvents();
    for (BrushCellWidget* cell : palette.findChildren<BrushCellWidget*>()) {
        if (cell->GetPresetIdx() == pen_idx) {
            SendPresetDrop(cell, QPoint(cell->width() / 4, cell->height() / 2),
                           QStringLiteral("user_reorder_a"));
            break;
        }
    }
    assert(PresetIndex("user_reorder_a") == a_after);
    palette.hide();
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
    TestPresetIconChoice();
    TestCellLabelLines();
    TestDropOnToolStrip();
    TestReorderInSubTool();

    std::cout << "Organização de pincéis (tópico + tags): todos os testes passaram." << std::endl;
    return 0;
}
