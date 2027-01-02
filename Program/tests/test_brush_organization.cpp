// F40 — organização dos pincéis por sub-ferramenta (tópico) e tags: persistência no `.drawbrush`,
// compatibilidade com arquivo antigo, filtro/busca da paleta e campos do editor. Não muda pixels.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/io/brush_file.hpp"
#include "../src/io/brush_palette_layout.hpp"
#include "../src/ui/brush/brush_cell_widget.hpp"
#include "../src/ui/brush/brush_editor_dialog.hpp"
#include "../src/ui/brush/brush_icon_dialog.hpp"
#include "../src/ui/brush/brush_icon_factory.hpp"
#include "../src/ui/brush/brush_icon_pad.hpp"
#include "../src/ui/brush/brush_icon_options.hpp"
#include "../src/ui/brush/brush_palette_filter.hpp"
#include "../src/ui/brush/brush_palette_widget.hpp"
#include "../src/ui/brush/brush_stroke_thumbnail.hpp"
#include "../src/ui/theme/theme.hpp"
#include "event_wait.hpp"
#include "../src/ui/brush/brush_preset_drag.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_strip_widget.hpp"

#include <QApplication>
#include <QMessageBox>
#include <QKeyEvent>
#include <QAction>
#include <QBuffer>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QToolButton>
#include <QFont>
#include <QFontMetrics>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QImage>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;
namespace fs = std::filesystem;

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

    // O editor abre já em "Imagem própria" e salvar mantém os bytes.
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

// F34: desenhar o ícone no editor. O desenho vira um PNG no lugar da imagem importada.
void TestDrawnIcon() {
    std::cout << "[11b] F34: ícone desenhado à mão\n";
    const auto send = [](QWidget& pad, QEvent::Type type, QPointF at) {
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, at, pad.mapToGlobal(at), Qt::LeftButton, held, Qt::NoModifier);
        QApplication::sendEvent(&pad, &event);
    };
    const auto line = [&send](QWidget& pad, QPointF from, QPointF to) {
        send(pad, QEvent::MouseButtonPress, from);
        send(pad, QEvent::MouseMove, to);
        send(pad, QEvent::MouseButtonRelease, to);
    };

    BrushIconDialog drawing({});
    drawing.show();
    QApplication::processEvents();
    auto* pad = drawing.findChild<BrushIconPad*>(QStringLiteral("pad"));
    auto* ok = drawing.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    auto* undo = drawing.findChild<QPushButton*>(QStringLiteral("btnUndo"));
    auto* eraser = drawing.findChild<QPushButton*>(QStringLiteral("btnEraser"));
    assert(pad && ok && undo && eraser);
    assert(pad->IsBlank() && !ok->isEnabled() && !undo->isEnabled());   // folha vazia não vira ícone
    const QPointF middle(pad->width() / 2, pad->height() / 2);
    line(*pad, middle, middle);   // um toque já marca
    assert(!pad->IsBlank() && ok->isEnabled());
    line(*pad, middle - QPointF(80, 0), middle + QPointF(80, 0));
    const QImage drawn = pad->Image();
    constexpr int kMid = kBrushIconSidePx / 2;
    assert(qAlpha(drawn.pixel(kMid + 30, kMid)) == 255 && qAlpha(drawn.pixel(kMid, 10)) == 0);
    eraser->click();
    line(*pad, middle - QPointF(0, 20), middle + QPointF(0, 20));
    assert(qAlpha(pad->Image().pixel(kMid, kMid)) == 0 && qAlpha(pad->Image().pixel(kMid + 30, kMid)) == 255);
    undo->click();
    assert(pad->Image() == drawn);
    const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!shots.isEmpty()) {
        drawing.grab().save(shots + "/brush_icon_dialog.png");
    }
    const std::vector<uint8_t> png = drawing.PngBytes();
    assert(BrushIconFactory::IsPresetImageValid(png) && png.size() <= kBrushPresetMaxIconBytes);
    BrushIconDialog again(png);   // continua de onde parou
    assert(again.findChild<BrushIconPad*>()->Image() == drawn);

    // Pela lista "Ícone": desistir mantém a escolha de antes; desenhar troca por "Imagem própria".
    BrushPreset preset;
    preset.id = "user_drawn_icon";
    preset.name = "Pincel Desenhado";
    preset.icon_key = "eraser";
    TestableEditor editor(preset);
    auto* combo = editor.findChild<QComboBox*>(QStringLiteral("comboIcon"));
    const int draw_entry = combo->findData(QStringLiteral("@draw"));
    assert(draw_entry >= 0);
    QTimer::singleShot(0, []() { qobject_cast<BrushIconDialog*>(QApplication::activeModalWidget())->reject(); });
    combo->setCurrentIndex(draw_entry);
    assert(combo->currentData().toString() == QStringLiteral("eraser"));
    QTimer::singleShot(0, [&line]() {
        auto* dialog = qobject_cast<BrushIconDialog*>(QApplication::activeModalWidget());
        line(*dialog->findChild<BrushIconPad*>(), QPointF(40, 40), QPointF(200, 200));
        dialog->accept();
    });
    combo->setCurrentIndex(draw_entry);
    assert(combo->currentData().toString() == QStringLiteral("@image"));
    editor.accept();
    assert(editor.GetPreset().icon_key.empty() && BrushIconFactory::IsPresetImageValid(editor.GetPreset().icon_image));
}

// F34a: o drop é enviado como evento sintético (QDrag::exec() abre um loop modal). O MIME leva o
// id estável, e a reconstrução da grade é diferida pelo widget para fora do evento.
void SendPresetDrop(QWidget* target, const QPoint& at, const QString& preset_id) {
    QMimeData mime;
    mime.setData(QString::fromLatin1(kBrushPresetIdMime), preset_id.toUtf8());
    QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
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
    QDragEnterEvent refuse(navigation->geometry().center(), Qt::MoveAction,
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

// A biblioteca abre sem descomprimir as pontas: o ícone da paleta abre só a que é desenhada.
void TestPaletteOpensOnlyVisibleTips() {
    std::cout << "[11] F40a: a paleta so abre a ponta dos pinceis a vista, e o icone e o mesmo\n";
    constexpr int kTips = 60;
    constexpr int kSide = 40;
    std::vector<BrushPreset> many;
    for (int i = 0; i < kTips; ++i) {
        BrushPreset p;
        p.id = "user_lazy_" + std::to_string(i);
        p.name = "Lazy " + std::to_string(i);
        p.is_builtin = false;
        p.tool_category = ToolCategory::Brush;
        std::vector<uint8_t> mask(kSide * kSide);
        for (int at = 0; at < kSide * kSide; ++at) {
            mask[at] = static_cast<uint8_t>((at * (i + 3)) % 256);
        }
        p.params.custom_tip = BrushTip::FromMask(kSide, kSide, std::move(mask));
        many.push_back(p);
    }
    auto& manager = BrushManager::Instance();
    manager.AddPresets(many);
    BrushManager reopened;   // como ao abrir o programa: vem do disco
    const auto deferred = [](const BrushManager& from) {
        return std::count_if(from.Presets().begin(), from.Presets().end(), [](const BrushPreset& p) {
            return p.id.starts_with("user_lazy_") && p.params.custom_tip->IsDeferred();
        });
    };
    assert(deferred(reopened) == kTips);
    manager = reopened;

    BrushPaletteWidget palette;
    palette.SetCategoryFilter(ToolCategory::Brush);
    palette.resize(240, 400);
    palette.show();
    QApplication::processEvents();
    const auto closed = deferred(manager);
    std::cout << "  pontas fechadas com a paleta aberta: " << closed << " de " << kTips << "\n";
    assert(closed > kTips / 2);
    const int last = PresetIndex("user_lazy_" + std::to_string(kTips - 1));
    assert(manager.GetPreset(last)->params.custom_tip->IsDeferred());
    for (QScrollBar* bar : palette.findChildren<QScrollBar*>()) {
        bar->setValue(bar->maximum());
    }
    QApplication::processEvents();
    assert(!manager.GetPreset(last)->params.custom_tip->IsDeferred());   // rolou até ela: abriu

    // O ícone preguiçoso desenha igual ao da ponta já aberta.
    const auto draw = [](const BrushPreset& preset) {
        QImage image(60, 40, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        const QIcon icon = BrushIconFactory::GetPresetIcon(preset);
        assert(!icon.isNull() && icon.actualSize(QSize(14, 14)) == QSize(14, 7));
        icon.paint(&painter, 2, 2, 14, 14);
        painter.drawPixmap(20, 2, icon.pixmap(QSize(36, 20)));
        return image;
    };
    assert(draw(many.back()) == draw(*manager.GetPreset(last)));
    palette.hide();
}

// As células são reaproveitadas: o que aparece tem de ser igual ao de uma paleta montada do zero.
void TestCellsAreReused() {
    std::cout << "[12] a paleta reaproveita as células, sem resto do que mostravam antes\n";
    auto& manager = BrushManager::Instance();
    const auto prepare = [](BrushPaletteWidget& palette) {
        Theme::Apply(&palette);
        palette.resize(240, 400);
        palette.show();
        QApplication::processEvents();
    };
    const auto search_of = [](BrushPaletteWidget& palette) {
        return palette.findChild<QLineEdit*>(QStringLiteral("brushPaletteSearch"));
    };
    const auto visible_cells = [](BrushPaletteWidget& palette) {
        std::vector<BrushCellWidget*> cells;
        for (auto* cell : palette.findChildren<BrushCellWidget*>()) {
            if (cell->isVisible()) {
                cells.push_back(cell);
            }
        }
        return cells;
    };
    BrushPaletteWidget palette;
    palette.SelectPreset(PresetIndex("builtin_oil"));
    prepare(palette);
    const auto first_cells = visible_cells(palette);
    assert(first_cells.size() > 10);

    const auto matches_fresh = [&](ToolCategory topic, const QString& query) {
        palette.SetCategoryFilter(topic);
        search_of(palette)->setText(query);
        QApplication::processEvents();
        BrushPaletteWidget fresh;
        if (palette.ActivePresetIdx() >= 0) {
            fresh.SelectPreset(palette.ActivePresetIdx());
        } else {
            fresh.SelectTool(palette.ActiveToolId());
        }
        fresh.SetCategoryFilter(topic);
        search_of(fresh)->setText(query);
        prepare(fresh);
        // Um texto mais largo de uma busca anterior pode ter alargado a paleta: as duas na mesma largura.
        const int width = std::max(palette.width(), fresh.width());
        palette.resize(width, palette.height());
        fresh.resize(width, fresh.height());
        QApplication::processEvents();
        const auto reused = visible_cells(palette);
        const auto created = visible_cells(fresh);
        assert(reused.size() == created.size());
        for (size_t i = 0; i < reused.size(); ++i) {
            assert(reused[i]->geometry() == created[i]->geometry());
            assert(reused[i]->toolTip() == created[i]->toolTip());
            assert(reused[i]->IsSelected() == created[i]->IsSelected());
            assert(reused[i]->grab().toImage() == created[i]->grab().toImage());
        }
        return reused.size();
    };
    const size_t all = matches_fresh(ToolCategory::Brush, "");
    const size_t some = matches_fresh(ToolCategory::Brush, "lazy 5");
    assert(some > 0 && some < all);
    (void)matches_fresh(ToolCategory::Pen, "");
    (void)matches_fresh(ToolCategory::Linework, "");
    (void)matches_fresh(ToolCategory::Eraser, "");
    assert(matches_fresh(ToolCategory::Brush, "") == all);
    assert(visible_cells(palette) == first_cells);   // os mesmos widgets, na mesma ordem

    // O clique na célula reaproveitada escolhe o pincel que ela mostra agora.
    BrushCellWidget* cell = first_cells.back();
    const auto mouse = [&](QEvent::Type type, const QPointF& at) {
        QMouseEvent event(type, at, cell->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(cell, &event);
    };
    int clicked = -1;
    const auto link = QObject::connect(cell, &BrushCellWidget::cellClicked, [&](ToolId, int idx) { clicked = idx; });
    mouse(QEvent::MouseButtonPress, QPointF(4, 4));
    assert(clicked == cell->GetPresetIdx() && palette.ActivePresetIdx() == clicked);

    // Apagar um pincel: as células seguintes andam, e a célula que sobra solta a ponta dele.
    const int doomed = PresetIndex("user_lazy_0");
    const std::weak_ptr<const BrushTip> tip = manager.GetPreset(doomed)->params.custom_tip;
    const int moved_from = cell->GetPresetIdx();
    manager.RemovePreset(doomed);
    palette.SelectTool(ToolId::Brush);
    palette.RefreshPresets();
    QApplication::processEvents();
    assert(!cell->isVisible() && cell->GetPresetIdx() == -1 && moved_from > doomed);
    assert(visible_cells(palette).size() == all - 1);
    assert(tip.expired());
    assert(matches_fresh(ToolCategory::Brush, "") == all - 1);
    QObject::disconnect(link);
}

// F40c: a prévia embaixo da grade mostra o pincel em uso, com os ajustes, e o que está sob o ponteiro.
void TestPreviewStrip() {
    std::cout << "[13] F40c: prévia do pincel em uso e do que está sob o ponteiro\n";
    ToolPanelWidget panel;
    Theme::Apply(&panel);
    panel.resize(260, 700);
    panel.show();
    auto* preview = panel.findChild<BrushStrokeThumbnail*>(QStringLiteral("brushPalettePreview"));
    auto* palette = panel.findChild<BrushPaletteWidget*>();
    assert(preview && palette);
    constexpr int kPreviewTimeoutMs = 5000;
    const auto wait = [&](auto&& condition) { return DrawTest::WaitFor(condition, kPreviewTimeoutMs); };
    const auto inked = [](const QImage& image) {
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixelColor(x, y) != QColor(Qt::white)) {
                    return true;
                }
            }
        }
        return false;
    };
    palette->SelectPreset(PresetIndex("builtin_oil"));
    assert(wait([&]() { return !preview->StripImage().isNull(); }));
    assert(preview->isVisible() && preview->StripImage().width() == BrushStrokeThumbnail::kStripWidth / 2);
    assert(inked(preview->StripImage()));

    // Mudar o tamanho no painel muda a prévia e o texto.
    BrushParams params = panel.CurrentParams();
    params.size = 12;
    panel.SetBrushParams(params);
    assert(wait([&]() { return preview->ShownSize() == 12; }));
    const QImage in_use = preview->StripImage();
    assert(preview->toolTip().startsWith("12 px"));

    // Sobre outro pincel: mostra o dele, sem escolher; ao sair, volta ao que está em uso.
    BrushCellWidget* other = nullptr;
    for (auto* cell : palette->findChildren<BrushCellWidget*>()) {
        if (cell->isVisible() && cell->GetPresetIdx() >= 0 && cell->GetPresetIdx() != palette->ActivePresetIdx()) {
            other = cell;
            break;
        }
    }
    assert(other);
    const int chosen = palette->ActivePresetIdx();
    QEnterEvent enter(QPointF(4, 4), QPointF(4, 4), other->mapToGlobal(QPointF(4, 4)));
    QApplication::sendEvent(other, &enter);
    assert(wait([&]() { return preview->StripImage() != in_use; }));
    assert(palette->ActivePresetIdx() == chosen);
    assert(panel.CurrentParams().size == 12);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(other, &leave);
    assert(wait([&]() { return preview->StripImage() == in_use; }));

    // Ferramenta que não pinta não tem prévia; ocultar vale até mandar mostrar, e avisa uma vez.
    panel.SelectTool(ToolId::Move);
    assert(!preview->isVisible());
    palette->SelectPreset(chosen);
    assert(preview->isVisible());
    int told = 0;
    QObject::connect(&panel, &ToolPanelWidget::brushPreviewShownChanged, [&](bool) { ++told; });
    panel.SetBrushPreviewShown(false);
    panel.SetBrushPreviewShown(false);
    assert(!preview->isVisible() && told == 1);
    // Mudou enquanto escondida: ao voltar, mostra o valor novo.
    params.size = 20;
    panel.SetBrushParams(params);
    panel.SetBrushPreviewShown(true);
    assert(wait([&]() { return preview->ShownSize() == 20; }) && preview->isVisible());
}

// F40b: favoritos (os atalhos da barra) e recentes juntam pincéis de qualquer sub-ferramenta.
void TestFavoritesAndRecents() {
    std::cout << "[14] F40b: favoritos e usados recentemente na lista de pincéis\n";
    using List = BrushPaletteWidget::List;
    ToolPanelWidget panel;
    panel.resize(260, 700);
    panel.show();
    auto* palette = panel.findChild<BrushPaletteWidget*>();
    auto* combo = panel.findChild<QComboBox*>(QStringLiteral("brushPaletteTagFilter"));
    auto* search = panel.findChild<QLineEdit*>(QStringLiteral("brushPaletteSearch"));
    auto* empty = panel.findChild<QLabel*>(QStringLiteral("brushPaletteEmptyList"));
    assert(palette && combo && search && empty);
    const int oil = PresetIndex("builtin_oil");
    const int pen = PresetIndex("builtin_pen");
    const auto shown = [&]() {
        std::vector<int> ids;
        for (auto* cell : palette->findChildren<BrushCellWidget*>()) {
            if (cell->isVisible()) {
                ids.push_back(cell->GetPresetIdx());
            }
        }
        return ids;
    };
    const auto cell_of = [&](int preset) {
        for (auto* cell : palette->findChildren<BrushCellWidget*>()) {
            if (cell->isVisible() && cell->GetPresetIdx() == preset) {
                return cell;
            }
        }
        return static_cast<BrushCellWidget*>(nullptr);
    };
    // Botão direito na célula e clique no item do menu, como o usuário.
    const auto choose_in_menu = [&](int preset, const QString& start) {
        bool found = false;
        QTimer::singleShot(0, [&]() {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            assert(menu);
            for (QAction* action : menu->actions()) {
                if (action->text().startsWith(start) && action->isEnabled()) {
                    found = true;
                    action->trigger();
                }
            }
            menu->close();
        });
        BrushCellWidget* cell = cell_of(preset);
        assert(cell);
        QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(4, 4), cell->mapToGlobal(QPoint(4, 4)));
        QApplication::sendEvent(cell, &event);
        return found;
    };

    palette->SelectPreset(pen);
    palette->SelectPreset(oil);
    combo->setCurrentIndex(static_cast<int>(List::Recent));
    assert((shown() == std::vector<int>{oil, pen}));   // o último usado na frente, de tópicos diferentes

    // Escolher na lista não a reordena; muda a sub-ferramenta e o pincel.
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(4, 4), cell_of(pen)->mapToGlobal(QPointF(4, 4)),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(cell_of(pen), &press);
    assert(palette->ActivePresetIdx() == pen && palette->CurrentCategory() == ToolCategory::Pen);
    assert((shown() == std::vector<int>{oil, pen}) && cell_of(pen)->IsSelected() && !cell_of(oil)->IsSelected());
    combo->setCurrentIndex(0);
    assert(palette->ShownList() == List::Topic && cell_of(pen) && !cell_of(oil));
    combo->setCurrentIndex(static_cast<int>(List::Recent));
    assert((shown() == std::vector<int>{pen, oil}));

    // Favoritos: vazio explica como marcar; marcar põe o atalho na barra, e tirar de lá tira daqui.
    combo->setCurrentIndex(static_cast<int>(List::Favorites));
    assert(shown().empty() && empty->isVisible());
    combo->setCurrentIndex(static_cast<int>(List::Recent));
    assert(!empty->isVisible());
    assert(choose_in_menu(oil, QStringLiteral("Pôr nos Favoritos")));
    assert(choose_in_menu(pen, QStringLiteral("Pôr nos Favoritos")));
    assert(panel.GetToolStrip()->Favorites().size() == 2);
    combo->setCurrentIndex(static_cast<int>(List::Favorites));
    assert((shown() == std::vector<int>{oil, pen}));
    search->setText(QStringLiteral("oleo"));
    assert(shown() == std::vector<int>{oil});
    search->clear();
    const bool removed = panel.GetToolStrip()->RemoveFavorite(QStringLiteral("builtin_pen"));
    assert(removed && shown() == std::vector<int>{oil});
    assert(choose_in_menu(oil, QStringLiteral("Tirar dos Favoritos")));
    assert(shown().empty() && panel.GetToolStrip()->Favorites().empty());

    // O botão da barra e uma ferramenta voltam para a sub-ferramenta, mesmo que seja a mesma.
    palette->SetCategoryFilter(palette->CurrentCategory());
    assert(palette->ShownList() == List::Topic && !shown().empty());
    combo->setCurrentIndex(static_cast<int>(List::Recent));
    panel.SelectTool(ToolId::Eraser);
    assert(palette->ShownList() == List::Topic && palette->CurrentCategory() == ToolCategory::Eraser);
    // Pincel que não está na lista à mostra: a paleta vai até ele.
    combo->setCurrentIndex(static_cast<int>(List::Favorites));
    palette->SelectPreset(oil);
    assert(palette->ShownList() == List::Topic && palette->IsPresetVisible(oil));

    // Apagado, some dos recentes.
    BrushPreset gone;
    gone.id = "user_gone_test";
    gone.name = "Vai sumir";
    BrushManager::Instance().AddPreset(gone);
    const int gone_idx = PresetIndex("user_gone_test");
    palette->RefreshPresets();
    palette->SelectPreset(gone_idx);
    combo->setCurrentIndex(static_cast<int>(List::Recent));
    assert(shown().front() == gone_idx);
    BrushManager::Instance().RemovePreset(static_cast<size_t>(gone_idx));
    palette->RefreshPresets();
    assert(palette->ShownList() == List::Recent && shown().front() == oil);
}

// O que se muda num pincel de fábrica (ícone importado, atalho, tags) sobrevive a fechar o programa.
void TestEditedBuiltinSurvivesRestart() {
    std::cout << "[15] pincel de fábrica alterado volta igual ao reabrir, e dá para voltar ao de fábrica\n";
    auto& manager = BrushManager::Instance();
    const auto index = static_cast<std::size_t>(PresetIndex("builtin_oil_pigment"));
    const BrushPreset factory = *manager.GetPreset(index);
    assert(factory.is_builtin && !manager.IsEditedBuiltin(index));

    QImage drawn(16, 16, QImage::Format_ARGB32);
    drawn.fill(Qt::red);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    assert(drawn.save(&buffer, "PNG"));
    BrushPreset edited = factory;
    edited.icon_image.assign(png.begin(), png.end());
    edited.icon_key.clear();
    edited.toolbar_shortcut = "Ctrl+Alt+9";
    edited.tags = {"meu"};
    edited.params.size = factory.params.size + 5;
    assert(manager.UpdatePreset(index, edited));

    const auto find = [](const BrushManager& from) {
        const BrushPreset* found = nullptr;
        for (const BrushPreset& preset : from.Presets()) {
            if (preset.id == "builtin_oil_pigment") {
                assert(!found);   // altera o de fábrica, não cria uma cópia
                found = &preset;
            }
        }
        assert(found);
        return found;
    };
    const BrushManager reopened;   // como ao abrir o programa: vem do disco
    const BrushPreset* back = find(reopened);
    assert(back->is_builtin && back->icon_image == edited.icon_image);
    assert(back->toolbar_shortcut == "Ctrl+Alt+9" && back->tags == edited.tags);
    assert(back->params.size == edited.params.size);
    std::size_t changed = 0;
    for (std::size_t i = 0; i < reopened.PresetCount(); ++i) {
        changed += reopened.IsEditedBuiltin(i) && reopened.Presets()[i].id == edited.id ? 1 : 0;
    }
    assert(changed == 1);

    assert(manager.RestoreBuiltin(index) && !manager.IsEditedBuiltin(index));
    assert(!manager.RestoreBuiltin(index));   // já é o de fábrica
    const BrushManager restored;
    assert(find(restored)->icon_image == factory.icon_image);
    assert(find(restored)->toolbar_shortcut.empty() && find(restored)->params.size == factory.params.size);
}

// Ordem e exclusão dos pincéis de fábrica sobrevivem a reabrir, e os excluídos podem voltar.
void TestBuiltinOrderAndRemovalSurviveRestart() {
    std::cout << "[16] pincéis de fábrica: ordem e exclusão continuam ao reabrir; dá para trazer de volta\n";
    auto& manager = BrushManager::Instance();
    const auto ids_of = [](const BrushManager& from) {
        std::vector<std::string> ids;
        for (const BrushPreset& preset : from.Presets()) {
            ids.push_back(preset.id);
        }
        return ids;
    };
    const auto at = [&](const std::string& id) { return static_cast<std::size_t>(PresetIndex(id)); };

    // Um de fábrica vai para antes de outro, e um terceiro para depois de um pincel do usuário.
    assert(manager.MovePreset(at("builtin_oil_pigment"), at("builtin_oil"), true));
    assert(manager.MovePreset(at("builtin_water"), at("user_reorder_a"), false));
    assert(ids_of(BrushManager()) == ids_of(manager));

    assert(manager.RemovedBuiltinCount() == 0);
    assert(manager.RemovePreset(at("builtin_chain")));
    const BrushManager without;
    assert(ids_of(without) == ids_of(manager) && without.RemovedBuiltinCount() == 1);

    // Pincel que a arrumação gravada não conhece (versão nova do programa): fica depois do anterior.
    const fs::path layout = fs::path(BrushManager::ConfigDirectory()) / kPaletteLayoutFile;
    std::vector<BrushPreset> newer = manager.Presets();
    BrushPreset added = newer.front();
    added.id = "builtin_futuro";
    newer.insert(newer.begin() + 1, added);
    ApplyPaletteLayout(BrushManager::ConfigDirectory(), newer);
    assert(newer.size() == manager.PresetCount() + 1 && newer[1].id == "builtin_futuro");

    manager.RestoreRemovedBuiltins();
    assert(manager.RemovedBuiltinCount() == 0 && manager.Presets().back().id == "builtin_chain");
    assert(ids_of(BrushManager()) == ids_of(manager));

    // Arquivo estragado: todos aparecem, na ordem do código.
    { std::ofstream(layout, std::ios::trunc) << "{nao e json"; }
    const BrushManager broken;
    assert(broken.PresetCount() == manager.PresetCount() && broken.Presets().front().id == "builtin_pen");
}

// Excluir pelo menu da grade pergunta antes: "Não" deixa tudo como estava.
void TestDeleteAsksFirst() {
    std::cout << "[17] excluir pincel pergunta antes\n";
    auto& manager = BrushManager::Instance();
    BrushPreset mine;
    mine.id = "user_delete_me";
    mine.name = "Meu Pincel";
    const int index = static_cast<int>(manager.AddPreset(mine));
    const auto exists = [&manager](const std::string& id) {
        return std::ranges::any_of(manager.Presets(), [&id](const BrushPreset& preset) { return preset.id == id; });
    };
    BrushPaletteWidget palette;
    int changes = 0;
    QObject::connect(&palette, &BrushPaletteWidget::presetsChanged, [&changes]() { ++changes; });
    const auto cells = palette.findChildren<BrushCellWidget*>();
    assert(!cells.empty());
    const auto answer = [&](int preset_idx, QMessageBox::StandardButton button) {
        QString text;
        QTimer::singleShot(0, [&text, button]() {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            assert(menu);
            QTimer::singleShot(0, [&text, button]() {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                assert(box);
                text = box->text();
                box->button(button)->click();
            });
            for (QAction* action : menu->actions()) {
                if (action->text() == QStringLiteral("Excluir Pincel...")) {
                    menu->setActiveAction(action);
                    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                    QApplication::sendEvent(menu, &enter);
                    return;
                }
            }
            assert(false);
        });
        emit cells.front()->cellContextMenu(QPoint(10, 10), ToolId::Brush, preset_idx);
        return text;
    };
    const size_t count = manager.PresetCount();
    assert(answer(index, QMessageBox::No).contains(QStringLiteral("Meu Pincel")));
    assert(manager.PresetCount() == count && changes == 0);
    assert(answer(index, QMessageBox::Yes).contains(QStringLiteral("Não dá para desfazer")));
    assert(manager.PresetCount() == count - 1 && !exists("user_delete_me") && changes == 1);

    // O de fábrica: o aviso diz que há volta, e há mesmo.
    assert(manager.RemovedBuiltinCount() == 0);
    assert(answer(PresetIndex("builtin_chain"), QMessageBox::Yes).contains(QStringLiteral("de fábrica")));
    assert(!exists("builtin_chain") && manager.RemovedBuiltinCount() == 1);
    manager.RestoreRemovedBuiltins();
    assert(exists("builtin_chain"));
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
    TestDrawnIcon();
    TestCellLabelLines();
    TestDropOnToolStrip();
    TestReorderInSubTool();
    TestPaletteOpensOnlyVisibleTips();
    TestCellsAreReused();
    TestPreviewStrip();
    TestFavoritesAndRecents();
    TestEditedBuiltinSurvivesRestart();
    TestBuiltinOrderAndRemovalSurviveRestart();
    TestDeleteAsksFirst();

    std::cout << "Organização de pincéis (tópico + tags): todos os testes passaram." << std::endl;
    return 0;
}
