// Pincéis de fábrica no menu da paleta: voltar um alterado e trazer os excluídos, e a atualização da
// paleta depois que um preset muda. Separado para manter brush_palette_widget.cpp no teto.
#include "brush_palette_widget.hpp"
#include "brush_display_name.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/ui_text.hpp"

#include <QMenu>
#include <QMessageBox>

namespace Draw {

void BrushPaletteWidget::AddRestoreBuiltinAction(QMenu& menu, int preset_idx) {
    if (!BrushManager::Instance().IsEditedBuiltin(static_cast<size_t>(preset_idx))) {
        return;
    }
    menu.addAction(UiText::tr("Voltar ao Pincel de Fábrica..."), this,
                   [this, preset_idx]() { RestoreBuiltinPreset(preset_idx); });
}

void BrushPaletteWidget::AddRestoreRemovedAction(QMenu& menu) {
    const size_t removed = BrushManager::Instance().RemovedBuiltinCount();
    if (removed == 0) {
        return;
    }
    menu.addAction(UiText::tr("Trazer de Volta Pincéis de Fábrica Excluídos (%1)").arg(removed), this, [this]() {
        BrushManager::Instance().RestoreRemovedBuiltins();
        BuildToolGrid();
        emit presetsChanged();
    });
}

void BrushPaletteWidget::RestoreBuiltinPreset(int preset_idx) {
    auto& manager = BrushManager::Instance();
    const BrushPreset* preset = manager.GetPreset(static_cast<size_t>(preset_idx));
    if (!preset) {
        return;
    }
    const auto answer = QMessageBox::question(
        this, UiText::tr("Voltar ao Pincel de Fábrica"),
        UiText::tr("Desfazer tudo o que você mudou em \"%1\" (ajustes, ícone, tags e atalho)?")
            .arg(BrushDisplayName(*preset)));
    if (answer != QMessageBox::Yes) {
        return;
    }
    const ToolCategory old_topic = preset->tool_category;
    if (manager.RestoreBuiltin(static_cast<size_t>(preset_idx))) {
        ShowChangedPreset(preset_idx, old_topic);
    }
}

void BrushPaletteWidget::ShowChangedPreset(int preset_idx, ToolCategory old_topic) {
    const BrushPreset* preset = BrushManager::Instance().GetPreset(static_cast<size_t>(preset_idx));
    if (!preset) {
        return;
    }
    if (active_preset_idx_ == preset_idx && preset->tool_category != old_topic) {
        SelectPreset(preset_idx);   // mudou de sub-ferramenta: segue o novo tópico
    } else {
        BuildToolGrid();
        emit brushPresetModified(*preset);
    }
}

} // namespace Draw
