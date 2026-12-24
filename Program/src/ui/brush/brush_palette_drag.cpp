// F34a — arrastar pincéis: soltar sobre um botão da faixa troca a sub-ferramenta; soltar sobre
// outra célula reordena dentro da mesma sub-ferramenta. Separado da paleta para manter o teto G5.
#include "brush_palette_widget.hpp"
#include "brush_preset_drag.hpp"
#include "../../brush/brush_manager.hpp"

#include <QMetaObject>

namespace Draw {

namespace {

// O id é a identidade; o índice muda a cada reordenação (I1).
size_t IndexOfPreset(const QString& key) {
    const auto& presets = BrushManager::Instance().Presets();
    for (size_t i = 0; i < presets.size(); ++i) {
        if (BrushPresetKey(presets[i]) == key) {
            return i;
        }
    }
    return presets.size();
}

} // namespace

void BrushPaletteWidget::MovePresetToCategory(const QString& preset_id, ToolCategory cat) {
    if (preset_id.isEmpty() || !IsPresetPlatformCategory(cat)) {
        return;
    }
    auto& manager = BrushManager::Instance();
    const size_t index = IndexOfPreset(preset_id);
    if (index >= manager.PresetCount()) {
        return;
    }
    BrushPreset edited = manager.Presets()[index];
    if (edited.tool_category == cat) {
        return;
    }
    edited.tool_category = cat;   // só a organização muda: os parâmetros do traço ficam
    if (!manager.UpdatePreset(index, edited)) {
        return;
    }
    // A grade é recriada no próximo turno: o widget de origem do arraste ainda está no evento.
    const int shown = static_cast<int>(index);
    QMetaObject::invokeMethod(this, [this, shown, cat]() {
        if (current_category_ != ToolCategory::All) {
            current_category_ = cat;
            UpdateHeaderTitle();
            BuildToolGrid();
        }
        SelectPreset(shown);
    }, Qt::QueuedConnection);
}

void BrushPaletteWidget::OnPresetDropped(const QString& preset_id,
                                         int target_idx,
                                         bool insert_before) {
    // Nas listas (favoritos, recentes) a ordem não é a da paleta: soltar não reordena.
    if (preset_id.isEmpty() || target_idx < 0 || ShownList() != List::Topic) {
        return;
    }
    auto& manager = BrushManager::Instance();
    const size_t from = IndexOfPreset(preset_id);
    const size_t to = static_cast<size_t>(target_idx);
    if (from >= manager.PresetCount() || to >= manager.PresetCount() || from == to) {
        return;
    }
    if (manager.Presets()[from].tool_category != manager.Presets()[to].tool_category) {
        return;   // reordenar é só dentro da mesma sub-ferramenta
    }

    // O índice ativo é posicional: lembrar o id e recolocá-lo depois do move.
    const std::string active_before = ActivePresetId();
    if (!manager.MovePreset(from, to, insert_before)) {
        return;
    }
    active_preset_idx_ = -1;
    if (!active_before.empty()) {
        const size_t moved_to = IndexOfPreset(QString::fromStdString(active_before));
        if (moved_to < manager.PresetCount()) {
            active_preset_idx_ = static_cast<int>(moved_to);
        }
    }
    QMetaObject::invokeMethod(this, [this]() { BuildToolGrid(); }, Qt::QueuedConnection);
}

} // namespace Draw
