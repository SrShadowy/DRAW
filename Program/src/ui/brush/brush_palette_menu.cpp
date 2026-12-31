// BrushPaletteWidget: o menu de contexto da grade (criar, importar, exportar e o que vale para um pincel).
#include "brush_palette_widget.hpp"
#include "assets_pack_ui.hpp"
#include "brush_export.hpp"
#include "brush_display_name.hpp"
#include "texture_library_dialog.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/ui_text.hpp"
#include "../theme/project/tool_panel_theme.hpp"

#include <QMenu>
#include <QMessageBox>

namespace Draw {

void BrushPaletteWidget::OnCellContextMenu(const QPoint& pos, ToolId id, int preset_idx) {
    Q_UNUSED(id);
    QMenu menu(this);
    menu.setStyleSheet(ThemeProject::ToolPanelTheme::ContextMenuStyle());

    menu.addAction(UiText::tr("Novo Pincel..."), this, &BrushPaletteWidget::OnCreateBrushClicked);
    menu.addAction(UiText::tr("Importar Pincéis (.drawbrush, .drawbrushes, .abr, .gbr, .gih, .kpp, .bundle)..."), this,
                   &BrushPaletteWidget::OnImportBrushesClicked);
    menu.addAction(UiText::tr("Exportar Pincéis Personalizados (.drawbrushes)..."), this,
                   [this]() {
                       ExportCustomBrushPackInteractive(this, own_gradients_ ? own_gradients_() : std::vector<GradientPreset>{});
                   });
    menu.addAction(UiText::tr("Biblioteca de Texturas..."), this, [this]() {
        TextureLibraryDialog dlg(this);
        dlg.exec();
    });
    menu.addAction(UiText::tr("Importar Biblioteca (.drawassets)..."), this,
                   &BrushPaletteWidget::OnImportAssetsPackClicked);
    menu.addAction(UiText::tr("Exportar Biblioteca (.drawassets)..."), this, [this]() {
        ExportAllAssetsPackInteractive(this, own_palettes_ ? own_palettes_() : std::vector<PaletteAsset>{});
    });

    AddRestoreRemovedAction(menu);

    QAction* show_preview = menu.addAction(UiText::tr("Mostrar Prévia do Pincel"), this, &BrushPaletteWidget::SetPreviewShown);
    show_preview->setCheckable(true);
    show_preview->setChecked(preview_shown_);
    show_preview->setVisible(!stroke_params_of_);   // com o traço nas células, não há prévia embaixo

    if (preset_idx >= 0) {
        const auto* preset = BrushManager::Instance().GetPreset(preset_idx);
        if (preset) {
            menu.addSeparator();
            menu.addAction(UiText::tr("Configurações do Pincel..."), this,
                           [this, preset_idx]() { OpenPresetEditor(preset_idx); });
            AddRestoreBuiltinAction(menu, preset_idx);

            menu.addAction(UiText::tr("Duplicar Pincel"), this, [this, preset_idx]() {
                const size_t new_idx =
                    BrushManager::Instance().DuplicatePreset(static_cast<size_t>(preset_idx));
                SelectPreset(static_cast<int>(new_idx));
                emit presetsChanged();
            });

            AddFavoriteAction(menu, *preset);

            menu.addAction(UiText::tr("Exportar Pincel (.drawbrush)..."), this,
                           [this, preset]() { ExportBrushFileInteractive(this, *preset); });

            menu.addAction(UiText::tr("Excluir Pincel..."), this, [this, preset_idx]() { DeletePreset(preset_idx); });
        }
    }

    menu.exec(pos);
}

void BrushPaletteWidget::DeletePreset(int preset_idx) {
    const BrushPreset* preset = BrushManager::Instance().GetPreset(static_cast<size_t>(preset_idx));
    if (!preset) {
        return;
    }
    // O de fábrica volta pelo menu; o da pessoa não tem volta.
    const QString question =
        preset->is_builtin
            ? UiText::tr("Excluir o pincel \"%1\"? Ele é de fábrica: dá para trazê-lo de volta pelo menu dos pincéis, sem as suas mudanças.")
            : UiText::tr("Excluir o pincel \"%1\"? Não dá para desfazer.");
    if (QMessageBox::question(this, UiText::tr("Excluir pincel"), question.arg(BrushDisplayName(*preset))) !=
        QMessageBox::Yes) {
        return;
    }
    const int active_before = active_preset_idx_;
    BrushManager::Instance().RemovePreset(static_cast<size_t>(preset_idx));
    if (active_before == preset_idx) {
        active_preset_idx_ = -1;
        active_tool_id_ = GetDefaultToolForCategory(current_category_);
        BuildToolGrid();
        emit toolSelected(active_tool_id_);
    } else {
        if (active_before > preset_idx) {
            --active_preset_idx_;
        }
        BuildToolGrid();
    }
    emit presetsChanged();   // F34c: o atalho do pincel apagado some
}

} // namespace Draw
