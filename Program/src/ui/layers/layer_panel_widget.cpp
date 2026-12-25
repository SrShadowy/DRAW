#include "layer_panel_widget.hpp"
#include "layer_row_builder.hpp"
#include "layer_row_menu.hpp"
#include "layer_action_handler.hpp"
#include "layer_reorder_handler.hpp"
#include "layer_batch_actions.hpp"
#include "layer_list_widgets.hpp"
#include "layer_list_scroll.hpp"
#include "../theme/project/layer_panel_theme.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QInputDialog>
#include <algorithm>

namespace Draw {

LayerPanelWidget::LayerPanelWidget(std::shared_ptr<Canvas> canvas, QWidget* parent)
    : QWidget(parent), canvas_(canvas) {
    SetupUI();
    RefreshList();
}

void LayerPanelWidget::SetCanvas(std::shared_ptr<Canvas> canvas) {
    canvas_ = canvas;
    selection_state_.Clear();
    if (auto* l = dynamic_cast<LayerListWidget*>(list_layers_)) {
        l->SetCanvas(canvas_);
    }
    RefreshList();
}

void LayerPanelWidget::SetupUI() {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(
        panel_m.panel_margin_px,
        panel_m.panel_margin_px,
        panel_m.panel_margin_px,
        panel_m.panel_margin_px);
    main_layout->setSpacing(panel_m.panel_spacing_px);

    SetupHeaderAndList(main_layout);
    SetupActionToolbar(main_layout);
}

void LayerPanelWidget::SetupHeaderAndList(QVBoxLayout* main_layout) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* head_l = new QHBoxLayout();
    head_l->setSpacing(panel_m.panel_spacing_px);

    auto* lbl_title = new QLabel(UiText::tr("Camadas"), this);
    lbl_title->setStyleSheet(ThemeProject::LayerPanelTheme::PanelTitleStyle());
    head_l->addWidget(lbl_title);

    search_edit_ = new QLineEdit(this);
    search_edit_->setPlaceholderText(UiText::tr("Buscar camadas..."));
    search_edit_->setStyleSheet(ThemeProject::LayerPanelTheme::SearchInputStyle());
    connect(search_edit_, &QLineEdit::textChanged, this, &LayerPanelWidget::OnSearchChanged);
    head_l->addWidget(search_edit_, 1);
    main_layout->addLayout(head_l);

    property_bar_ = new LayerPropertyBar(this);
    connect(property_bar_, &LayerPropertyBar::blendModeChanged, this, &LayerPanelWidget::OnBlendModeChanged);
    connect(property_bar_, &LayerPropertyBar::opacityChanged, this, &LayerPanelWidget::OnOpacityChanged);
    connect(property_bar_, &LayerPropertyBar::lockAlphaToggled, this, &LayerPanelWidget::OnLockAlphaToggled);
    connect(property_bar_, &LayerPropertyBar::clippingToggled, this, &LayerPanelWidget::OnClippingToggled);
    connect(property_bar_, &LayerPropertyBar::referenceToggled, this, &LayerPanelWidget::OnReferenceToggled);
    connect(property_bar_, &LayerPropertyBar::layerColorToggled, this, &LayerPanelWidget::OnLayerColorToggled);
    connect(property_bar_, &LayerPropertyBar::layerColorChanged, this, &LayerPanelWidget::OnLayerColorChanged);
    connect(property_bar_, &LayerPropertyBar::borderToggled, this, &LayerPanelWidget::OnBorderToggled);
    connect(property_bar_, &LayerPropertyBar::borderColorChanged, this, &LayerPanelWidget::OnBorderColorChanged);
    connect(property_bar_, &LayerPropertyBar::borderWidthChanged, this, &LayerPanelWidget::OnBorderWidthChanged);
    connect(property_bar_, &LayerPropertyBar::borderHardnessChanged, this, &LayerPanelWidget::OnBorderHardnessChanged);
    main_layout->addWidget(property_bar_);

    auto* l_list = new LayerListWidget(this);
    l_list->SetCanvas(canvas_);
    l_list->reorder_fn = [this](int from_idx, const LayerDrop& drop) {
        OnRowsReordered(from_idx, drop);
    };
    list_layers_ = l_list;
    list_layers_->setStyleSheet(ThemeProject::LayerPanelTheme::LayerListStyle());
    list_layers_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_layers_, &QListWidget::currentRowChanged, this, &LayerPanelWidget::OnLayerSelected);
    connect(list_layers_, &QListWidget::customContextMenuRequested, this, &LayerPanelWidget::OnContextMenu);
    main_layout->addWidget(list_layers_, 1);
}

void LayerPanelWidget::AppendLayerItem(const LayerRowState& state, int& selected_row) {
    auto* item = new QListWidgetItem();
    item->setData(Qt::UserRole, static_cast<int>(state.index));
    item->setSizeHint(QSize(200, 40));
    list_layers_->addItem(item);

    if (state.is_active) {
        selected_row = list_layers_->count() - 1;
    }

    QWidget* row_w = LayerRowBuilder::BuildRowWidget(
        *this, *canvas_, state.index, state.is_active, state.is_selected, item);
    if (row_w) {
        list_layers_->setItemWidget(item, row_w);
    }
}

void LayerPanelWidget::RefreshList() {
    LayerListScroll scroll(*list_layers_);
    const auto is_active = [](const LayerRowState& state) { return state.is_active; };
    const auto shown = std::find_if(row_states_.begin(), row_states_.end(), is_active);
    const Layer* shown_active = shown != row_states_.end() ? shown->layer : nullptr;   // só para comparar
    list_layers_->blockSignals(true);
    list_layers_->clear();
    row_states_.clear();
    thumbnails_refresh_pending_ = false;   // as linhas novas pedem a própria miniatura

    if (!canvas_) {
        selection_state_.Clear();
        list_layers_->blockSignals(false);
        return;
    }

    Layer* active = canvas_->ActiveLayer();
    selection_state_.PruneMissing(*canvas_, active ? active->Id() : 0);

    row_states_ = LayerRowBuilder::CaptureRowStates(*this, *canvas_);
    int selected_row = -1;
    for (const LayerRowState& state : row_states_) {
        AppendLayerItem(state, selected_row);
    }

    if (selected_row >= 0) {
        list_layers_->setCurrentRow(selected_row);
    }
    list_layers_->blockSignals(false);

    if (search_edit_ && !search_edit_->text().trimmed().isEmpty()) {
        OnSearchChanged(search_edit_->text());
    }
    scroll.Restore(active != shown_active);
    SyncActiveLayerControls(canvas_->ActiveLayer());
}

void LayerPanelWidget::SyncActiveControls() {
    SyncActiveLayerControls(canvas_ ? canvas_->ActiveLayer() : nullptr);
}

void LayerPanelWidget::UpdateRowsHighlight() {
    if (!canvas_) {
        return;
    }
    size_t active_idx = canvas_->ActiveLayerIndex();
    for (int r = 0; r < list_layers_->count(); ++r) {
        auto* item = list_layers_->item(r);
        if (!item) {
            continue;
        }
        size_t idx = static_cast<size_t>(item->data(Qt::UserRole).toInt());
        QWidget* w = list_layers_->itemWidget(item);
        auto* row_w = dynamic_cast<LayerRowWidget*>(w);
        if (row_w) {
            const Layer* layer = canvas_->GetLayer(idx);
            bool is_active = (idx == active_idx);
            bool is_selected = (layer && selection_state_.IsSelected(layer->Id()));
            bool is_folder = (layer && layer->Type() == LayerType::Folder);
            row_w->SetSelectionVisual(is_active, is_selected, is_folder);
            // row_states_ descreve o que a linha mostra: acompanha o realce trocado sem reconstruir.
            if (static_cast<size_t>(r) < row_states_.size()) {
                row_states_[static_cast<size_t>(r)].is_active = is_active;
                row_states_[static_cast<size_t>(r)].is_selected = is_selected;
            }
        }
    }
}

void LayerPanelWidget::UpdateThumbnails() {
    thumbnails_refresh_pending_ = false;
    if (canvas_ && list_layers_) {
        LayerRowBuilder::UpdateListThumbnails(*list_layers_, *canvas_);
    }
}

void LayerPanelWidget::SyncActiveLayerControls(Layer* active) {
    if (!active) {
        return;
    }

    property_bar_->SyncActiveLayer(active);
    emit activeLayerTypeChanged(active->Type());

    if (btn_group_) {
        btn_group_->setToolTip(active->ParentFolderId() != 0 ? UiText::tr("Desagrupar (Tornar Raiz)") : UiText::tr("Agrupar em Pasta"));
    }
}

void LayerPanelWidget::OnContextMenu(const QPoint& pos) {
    if (!canvas_) {
        return;
    }
    LayerRowMenu::ShowContextMenu(*this, *canvas_, history_, pos, *list_layers_);
}

void LayerPanelWidget::OnSearchChanged(const QString& query) {
    QString q = query.trimmed().toLower();
    for (int r = 0; r < list_layers_->count(); ++r) {
        auto* item = list_layers_->item(r);
        if (!item) {
            continue;
        }
        size_t idx = static_cast<size_t>(item->data(Qt::UserRole).toInt());
        const Layer* l = canvas_->GetLayer(idx);
        bool match = q.isEmpty() || (l && QString::fromStdString(l->Name()).toLower().contains(q));
        item->setHidden(!match);
    }
}

std::vector<int> LayerPanelWidget::VisibleLayerIdsInOrder() const {
    std::vector<int> ids;
    if (!canvas_ || !list_layers_) {
        return ids;
    }
    ids.reserve(static_cast<size_t>(list_layers_->count()));
    for (int r = 0; r < list_layers_->count(); ++r) {
        auto* item = list_layers_->item(r);
        if (!item || item->isHidden()) {
            continue;
        }
        size_t idx = static_cast<size_t>(item->data(Qt::UserRole).toInt());
        if (const Layer* l = canvas_->GetLayer(idx)) {
            ids.push_back(l->Id());
        }
    }
    return ids;
}

void LayerPanelWidget::HandleLayerClick(size_t layer_idx, Qt::KeyboardModifiers mods) {
    if (!canvas_) {
        return;
    }
    const bool shift_held = (mods & Qt::ShiftModifier) != 0;
    const bool ctrl_held = (mods & Qt::ControlModifier) != 0;
    const std::vector<int> visible_ids = shift_held ? VisibleLayerIdsInOrder() : std::vector<int>{};
    int target_idx = selection_state_.ApplyClick(*canvas_, layer_idx, shift_held, ctrl_held, visible_ids);
    if (target_idx < 0) {
        return;
    }

    list_layers_->blockSignals(true);
    for (int r = 0; r < list_layers_->count(); ++r) {
        auto* item = list_layers_->item(r);
        if (item && item->data(Qt::UserRole).toInt() == target_idx) {
            list_layers_->setCurrentItem(item);
            break;
        }
    }
    list_layers_->blockSignals(false);

    SyncActiveControls();
    UpdateRowsHighlight();
}

void LayerPanelWidget::OnLayerSelected(int row) {
    if (row < 0 || !canvas_) {
        return;
    }
    auto* item = list_layers_->item(row);
    if (!item) {
        return;
    }
    size_t idx = static_cast<size_t>(item->data(Qt::UserRole).toInt());
    HandleLayerClick(idx, QApplication::keyboardModifiers());
}

void LayerPanelWidget::OnMoveLayerUpClicked() {
    if (canvas_) {
        LayerReorderHandler::MoveUp(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnMoveLayerDownClicked() {
    if (canvas_) {
        LayerReorderHandler::MoveDown(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnGroupToggleClicked() {
    if (canvas_) {
        LayerReorderHandler::ToggleGroup(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnOpacityChanged(int value) {
    if (canvas_) {
        LayerBatchActions::ApplyOpacity(*this, *canvas_, history_, value);
    }
}

void LayerPanelWidget::OnBlendModeChanged(int idx) {
    if (canvas_) {
        LayerBatchActions::ApplyBlendChoice(*this, *canvas_, history_, idx);
    }
}

void LayerPanelWidget::OnClippingToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyClipping(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnLockAlphaToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyLockAlpha(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnReferenceToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyReference(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnLayerColorToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyLayerColorEnabled(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnLayerColorChanged(Color32 main_col, Color32 sub_col) {
    if (canvas_) {
        LayerBatchActions::ApplyLayerColor(*this, *canvas_, history_, main_col, sub_col);
    }
}

void LayerPanelWidget::OnBorderToggled(bool checked) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetEnabled(checked);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnBorderColorChanged(Color32 color) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetColor(color);
    border.SetEnabled(true);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnBorderWidthChanged(int width_px) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetWidthPx(width_px);
    border.SetEnabled(true);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnBorderHardnessChanged(int percent) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetHardness(percent / 100.0);
    border.SetEnabled(true);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnNewLayerClicked() {
    if (coop_hooks_.in_session && coop_hooks_.in_session() && coop_hooks_.add_layer) {
        const Layer* active = canvas_ ? canvas_->ActiveLayer() : nullptr;
        coop_hooks_.add_layer(std::string(), active ? active->Id() : -1);
        return;
    }
    if (canvas_) {
        LayerActionHandler::NewLayer(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnAddFolderClicked() {
    if (canvas_) {
        LayerActionHandler::AddFolder(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnMergeDownClicked() {
    if (CoopRequestsMergeDown()) return;
    if (canvas_) {
        LayerActionHandler::MergeDown(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnMergeVisibleClicked() {
    if (canvas_) {
        LayerActionHandler::MergeShown(*this, *canvas_, history_, /*flatten=*/false);
    }
}

void LayerPanelWidget::OnFlattenClicked() {
    if (canvas_) {
        LayerActionHandler::MergeShown(*this, *canvas_, history_, /*flatten=*/true);
    }
}

void LayerPanelWidget::OnDeleteLayerClicked() {
    if (canvas_) {
        LayerActionHandler::DeleteLayer(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::PromptRenameLayer(Layer* layer) {
    LayerRowBuilder::PromptRenameLayer(*this, layer);
}

void LayerPanelWidget::OnRowsReordered(int from_idx, const LayerDrop& drop) {
    if (canvas_) {
        LayerReorderHandler::Reorder(*this, *canvas_, history_, from_idx, drop);
    }
}

} // namespace Draw
