#include "layer_batch_actions.hpp"
#include "layer_panel_widget.hpp"
#include "layer_property_bar.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <cmath>

namespace Draw {

namespace {

std::vector<Layer*> ResolveTargetLayers(LayerPanelWidget& panel, Canvas& canvas, Layer* fallback) {
    std::vector<Layer*> targets;
    const auto& sel = panel.SelectionState();
    if (fallback && sel.Count() > 1 && sel.IsSelected(fallback->Id())) {
        for (size_t idx : sel.SelectedIndicesAscending(canvas)) {
            if (Layer* l = canvas.GetLayer(idx)) {
                targets.push_back(l);
            }
        }
    }
    if (targets.empty() && fallback) {
        targets.push_back(fallback);
    }
    return targets;
}

} // namespace

void LayerBatchActions::ApplyVisibility(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                        Layer* clicked_layer, bool new_visible) {
    auto targets = ResolveTargetLayers(panel, canvas, clicked_layer);
    bool changed = false;
    for (Layer* l : targets) {
        bool old_v = l->IsVisible();
        if (old_v != new_visible) {
            if (history) {
                history->RecordVisibility(l->Id(), old_v, new_visible);
            }
            l->SetVisible(new_visible);
            changed = true;
        }
    }
    if (changed) {
        panel.RefreshList();
        emit panel.layerAppearanceChanged();
    }
}

void LayerBatchActions::ApplyLocked(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                    Layer* clicked_layer, bool locked) {
    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, clicked_layer)) {
        if (l->IsLocked() == locked) {
            continue;
        }
        if (history) {
            history->RecordLocked(l->Id(), l->IsLocked(), locked);
        }
        l->SetLocked(locked);
        changed = true;
    }
    if (changed) {
        panel.RefreshList();
        emit panel.layerMetadataChanged();
    }
}

void LayerBatchActions::ApplyOpacity(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, int value) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }

    float new_val = value / 100.0f;
    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, active)) {
        float old_val = l->Opacity();
        if (std::abs(old_val - new_val) > 0.001f) {
            if (history) {
                history->RecordOpacity(l->Id(), old_val, new_val);
            }
            l->SetOpacity(new_val);
            changed = true;
        }
    }
    if (changed) {
        emit panel.layerAppearanceChanged();
    }
}

void LayerBatchActions::ApplyBlendChoice(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, int choice) {
    if (choice == LayerPropertyBar::kPassThroughFolder) {
        ApplyPassThrough(panel, canvas, history);
        return;
    }
    ApplyBlendMode(panel, canvas, history, static_cast<BlendMode>(choice));
}

void LayerBatchActions::ApplyBlendMode(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, BlendMode new_mode) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }

    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, active)) {
        const bool isolates = l->Type() == LayerType::Folder;   // escolher um modo isola a pasta
        if (l->Mode() != new_mode || l->IsolatesContent() != isolates) {
            if (history) {
                history->RecordBlendMode(l->Id(), l->Mode(), new_mode, l->IsolatesContent(), isolates);
            }
            l->SetBlendMode(new_mode);
            l->SetIsolated(isolates);
            changed = true;
        }
    }
    if (changed) {
        emit panel.layerAppearanceChanged();
    }
}

void LayerBatchActions::ApplyPassThrough(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, canvas.ActiveLayer())) {
        if (!l->IsolatesContent()) {
            continue;
        }
        if (history) {
            history->RecordBlendMode(l->Id(), l->Mode(), BlendMode::Normal, true, false);
        }
        l->SetBlendMode(BlendMode::Normal);
        l->SetIsolated(false);
        changed = true;
    }
    if (changed) {
        emit panel.layerAppearanceChanged();
    }
}

void LayerBatchActions::ApplyClipping(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }

    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, active)) {
        if (l->Type() != LayerType::Folder && l->IsClippingGroup() != checked) {
            if (history) {
                history->RecordClipping(l->Id(), l->IsClippingGroup(), checked);
            }
            l->SetClippingGroup(checked);
            changed = true;
        }
    }
    if (changed) {
        panel.RefreshList();
        emit panel.layerAppearanceChanged();
    }
}

void LayerBatchActions::ApplyLockAlpha(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }

    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, active)) {
        if (l->Type() != LayerType::Folder && l->IsLockTransparency() != checked) {
            if (history) {
                history->RecordLockAlpha(l->Id(), l->IsLockTransparency(), checked);
            }
            l->SetLockTransparency(checked);
            changed = true;
        }
    }
    if (changed) {
        emit panel.layerMetadataChanged();
    }
}

void LayerBatchActions::ApplyReference(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }

    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, active)) {
        if (l->Type() != LayerType::Folder && l->IsReference() != checked) {
            if (history) {
                history->RecordReference(l->Id(), l->IsReference(), checked);
            }
            l->SetReference(checked);
            changed = true;
        }
    }
    if (changed) {
        emit panel.layerMetadataChanged();
    }
}

void LayerBatchActions::ApplyLayerColorEnabled(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }

    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, active)) {
        if (l->HasLayerColor() != checked) {
            if (history) {
                history->RecordLayerColorEnabled(l->Id(), l->HasLayerColor(), checked);
            }
            l->SetLayerColorEnabled(checked);
            changed = true;
        }
    }
    if (changed) {
        panel.RefreshList();
        emit panel.layerAppearanceChanged();
    }
}

void LayerBatchActions::ApplyLayerColor(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                        Color32 main_col, Color32 sub_col) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }

    bool changed = false;
    for (Layer* l : ResolveTargetLayers(panel, canvas, active)) {
        if (history) {
            history->RecordLayerColor(l->Id(), l->LayerColor(), main_col, l->SubColor(), sub_col);
        }
        l->SetLayerColor(main_col);
        l->SetSubColor(sub_col);
        changed = true;
    }
    if (changed) {
        panel.RefreshList();
        emit panel.layerAppearanceChanged();
    }
}

void LayerBatchActions::ApplyBorder(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                    const BorderEffect& border) {
    Layer* active = canvas.ActiveLayer();
    if (!active) {
        return;
    }
    bool changed = false;
    for (Layer* layer : ResolveTargetLayers(panel, canvas, active)) {
        // Vale para pasta (contorna o conjunto) e para camada (contorna o que ela desenha).
        if (layer->Border() == border) {
            continue;
        }
        const BorderEffect old = layer->Border();
        if (history) {
            history->RecordBorder(layer->Id(), old, border);
        }
        layer->SetBorder(border);
        changed = true;
    }
    if (changed) {
        panel.RefreshList();
        emit panel.layerAppearanceChanged();
        emit panel.layerMetadataChanged();
    }
}

void LayerBatchActions::ApplyColorTag(LayerPanelWidget& panel, Canvas& canvas, Layer* clicked_layer, uint32_t color_tag) {
    auto targets = ResolveTargetLayers(panel, canvas, clicked_layer);
    if (targets.empty()) {
        return;
    }

    for (Layer* l : targets) {
        l->SetColorTag(color_tag);
    }
    panel.RefreshList();
    emit panel.layerMetadataChanged();
}

void LayerBatchActions::DuplicateLayers(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* clicked_layer) {
    auto targets = ResolveTargetLayers(panel, canvas, clicked_layer);
    if (targets.empty()) {
        return;
    }

    std::vector<int> new_ids;
    for (auto it = targets.rbegin(); it != targets.rend(); ++it) {
        Layer* src = *it;
        int cur_idx = canvas.FindLayerIndexById(src->Id());
        if (cur_idx < 0) {
            continue;
        }

        auto clone = src->Clone();
        clone->SetName(src->Name() + TranslateUiText("Draw::UiText", " (cópia)"));
        clone->SetId(canvas.NextLayerId());
        size_t insert_idx = static_cast<size_t>(cur_idx) + 1;
        canvas.InsertLayer(insert_idx, clone);
        if (history) {
            history->RecordAddLayer(insert_idx, clone);
        }
        new_ids.push_back(clone->Id());
    }

    if (!new_ids.empty()) {
        panel.SelectionState().Clear();
        for (int id : new_ids) {
            if (panel.SelectionState().Count() == 0) {
                panel.SelectionState().SelectSingle(id);
            } else {
                panel.SelectionState().ToggleCtrl(id, new_ids.front());
            }
        }
        panel.RefreshList();
        emit panel.layerChanged();
    }
}

} // namespace Draw
