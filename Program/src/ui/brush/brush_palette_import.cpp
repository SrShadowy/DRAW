// BrushPaletteWidget: trazer pincéis e bibliotecas de arquivo, e o resumo do que entrou.
#include "brush_palette_widget.hpp"
#include "assets_pack_ui.hpp"
#include "brush_import.hpp"
#include "brush_shortcuts.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/ui_text.hpp"
#include "../shortcuts/shortcut_registry.hpp"

#include <QFileDialog>
#include <QMessageBox>

namespace Draw {

// SPEC-005/006: pontas de .abr, .gbr, .gih, .kpp e .bundle viram presets "Custom" (a ponta fica no pincel).
void BrushPaletteWidget::OnImportBrushesClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, UiText::tr("Importar Pincéis"), "", BrushImportFileFilter());
    if (path.isEmpty()) return;

    BrushImportReport report = ImportBrushFile(path);
    if (!report.ok) {
        QMessageBox::warning(this, UiText::tr("Importar Pincéis"), UiText::tr("Nenhum pincel importado.\n") + report.error);
        return;
    }

    auto& manager = BrushManager::Instance();
    const size_t first_new = manager.PresetCount();
    const int lost_shortcuts = DropTakenBrushShortcuts(
        report.presets, shortcut_registry_ ? *shortcut_registry_ : ShortcutRegistry());
    manager.AddPresets(report.presets);
    SelectPreset(static_cast<int>(first_new));   // importados ficam em Brush, como antes
    emit presetsChanged();

    QString summary = UiText::tr("%1 pincel(is) importado(s).").arg(report.presets.size());
    if (report.skipped_computed > 0) {
        summary += UiText::tr("\n%1 pincel(is) computado(s) ignorado(s): não têm ponta de imagem.")
                       .arg(report.skipped_computed);
    }
    if (report.skipped_invalid > 0) {
        summary += UiText::tr("\n%1 ponta(s) corrompida(s) ignorada(s).").arg(report.skipped_invalid);
    }
    const int gradients = add_gradients_ ? add_gradients_(report.gradients) : 0;   // F55
    if (gradients > 0) {
        summary += UiText::tr("\n%1 degradê(s) adicionado(s) à ferramenta Gradiente.").arg(gradients);
    }
    if (lost_shortcuts > 0) {
        summary += UiText::tr("\n%1 pincel(is) sem o atalho de teclado: a tecla já está em uso.")
                       .arg(lost_shortcuts);
    }
    if (!report.error.isEmpty()) {
        summary += "\n" + report.error;
    }
    QMessageBox::information(this, UiText::tr("Importar Pincéis"), summary);
}

// F40f: pacote .drawassets (pincéis, texturas e paletas); texturas já gravadas, pincéis e paletas
// entram pelas vias de sempre.
void BrushPaletteWidget::OnImportAssetsPackClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, UiText::tr("Importar Biblioteca"), "",
        UiText::tr("Pacote de Recursos DRAW (*.drawassets);;Todos os arquivos (*)"));
    if (path.isEmpty()) {
        return;
    }
    AssetsPackImportReport report = ImportAssetsPackFile(path);
    if (!report.ok) {
        QMessageBox::warning(this, UiText::tr("Importar Biblioteca"),
                             UiText::tr("Nenhum recurso importado.\n") + report.error);
        return;
    }
    auto& manager = BrushManager::Instance();
    const size_t first_new = manager.PresetCount();
    const int lost_shortcuts = DropTakenBrushShortcuts(
        report.presets, shortcut_registry_ ? *shortcut_registry_ : ShortcutRegistry());
    if (!report.presets.empty()) {
        manager.AddPresets(report.presets);
        SelectPreset(static_cast<int>(first_new));
        emit presetsChanged();
    }
    const int palettes = add_palettes_ ? add_palettes_(report.palettes) : 0;
    QString summary = UiText::tr("%1 pincel(is), %2 textura(s) e %3 paleta(s) importados.")
                          .arg(report.presets.size())
                          .arg(report.added_textures)
                          .arg(palettes);
    if (report.skipped_invalid > 0) {
        summary += UiText::tr("\n%1 entrada(s) corrompida(s) ignorada(s).").arg(report.skipped_invalid);
    }
    if (report.skipped_duplicates > 0) {
        summary += UiText::tr("\n%1 textura(s) repetida(s) ignorada(s).").arg(report.skipped_duplicates);
    }
    if (lost_shortcuts > 0) {
        summary += UiText::tr("\n%1 pincel(is) sem o atalho de teclado: a tecla já está em uso.")
                       .arg(lost_shortcuts);
    }
    QMessageBox::information(this, UiText::tr("Importar Biblioteca"), summary);
}

} // namespace Draw
