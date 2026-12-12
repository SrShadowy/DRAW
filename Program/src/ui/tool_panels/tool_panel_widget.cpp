#include "tool_panel_widget.hpp"
#include "tool_panel_sections.hpp"
#include "tool_panel_state_sync.hpp"
#include "../theme/theme.hpp"
#include "../../io/brush_state_store.hpp"
#include "../../brush/brush_manager.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <cmath>
#include <algorithm>

namespace Draw {

ToolPanelWidget::ToolPanelWidget(QWidget* parent)
    : QWidget(parent) {
    params_ = palette_.ActiveBrushParams();
    SetupUI();
}

void ToolPanelWidget::SetupUI() {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* root_layout = new QHBoxLayout(this);
    root_layout->setContentsMargins(0, 0, 0, 0);
    root_layout->setSpacing(0);

    tool_strip_ = new ToolStripWidget(this);
    root_layout->addWidget(tool_strip_);

    auto* scroll_area = new QScrollArea(this);
    scroll_area->setWidgetResizable(true);
    scroll_area->setFrameShape(QFrame::NoFrame);

    auto* content_widget = new QWidget(scroll_area);
    auto* main_layout = new QVBoxLayout(content_widget);
    main_layout->setContentsMargins(
        panel_m.panel_margin_px,
        panel_m.panel_margin_px,
        panel_m.panel_margin_px,
        panel_m.panel_margin_px);
    main_layout->setSpacing(panel_m.panel_spacing_px + 1);

    brush_palette_ = new BrushPaletteWidget(this);
    connect(brush_palette_, &BrushPaletteWidget::toolSelected, this, &ToolPanelWidget::OnToolSelected);
    connect(brush_palette_, &BrushPaletteWidget::brushPresetSelected, this, &ToolPanelWidget::OnPresetSelected);
    connect(brush_palette_, &BrushPaletteWidget::brushPresetModified, this, &ToolPanelWidget::OnPresetModified);
    main_layout->addWidget(brush_palette_);

    connect(tool_strip_, &ToolStripWidget::categorySelected, brush_palette_, &BrushPaletteWidget::SetCategoryFilter);
    // Pelo SelectTool: o botão da faixa volta ao último item da categoria (memória de seleção).
    connect(tool_strip_, &ToolStripWidget::toolSelected, this, &ToolPanelWidget::SelectTool);

    SetupBrushControls(main_layout);

    move_controls_container_ = ToolPanelSections::BuildMoveOptions(
        this, main_layout, [this](int dx, int dy) {
            emit moveNudgeRequested(dx, dy);
        });

    linework_controls_container_ = ToolPanelSections::BuildLineworkOptions(
        this, main_layout, kLineworkDefaultWeightSliderPx, [this](int weight_px) {
            emit lineworkWeightChanged(weight_px);
        });

    selection_controls_container_ = ToolPanelSections::BuildSelectionOptions(
        this, main_layout, /*initial_filled=*/false,
        [this](bool filled) { emit selectionFillChanged(filled); },
        [this](bool expand) { emit selectionMorphRequested(expand); });

    bucket_controls_ = ToolPanelSections::BuildBucketOptions(this, main_layout, [this]() {
        OnBucketControlsChanged();
    });

    main_layout->addStretch();
    scroll_area->setWidget(content_widget);
    root_layout->addWidget(scroll_area, 1);
}

void ToolPanelWidget::SetupBrushControls(QVBoxLayout* main_layout) {
    const auto& panel_m = Theme::Active().metrics.panel;
    brush_controls_container_ = new QWidget(this);
    auto* brush_l = new QVBoxLayout(brush_controls_container_);
    brush_l->setContentsMargins(0, 0, 0, 0);
    brush_l->setSpacing(panel_m.panel_spacing_px + 1);

    combo_stabilizer_ = ToolPanelSections::BuildStabilizerRow(
        this,
        brush_l,
        5,
        [this](int index) {
            OnStabilizerChanged(index);
        });

    ToolPanelSections::BuildSizePresets(this, brush_l, [this](double size) {
        OnSizePresetClicked(size);
    });

    SetupBrushSliders(brush_l);
    mix_controls_ = ToolPanelSections::BuildMixOptions(
        this, brush_l,
        [this](ColorMixMode mode) {
            params_.mix_mode = mode;
            PersistActiveParams();
            emit paramsChanged(params_);
        },
        [this](int value) { ApplyScaledParam(&BrushParams::smudge_paint, mix_controls_.paint_value, value, 0.01); });
    SyncAllSlidersToParams();
    main_layout->addWidget(brush_controls_container_);
}

void ToolPanelWidget::SetupBrushSliders(QVBoxLayout* brush_layout) {
    QWidget* size_row = nullptr;
    slider_size_ = ToolPanelSections::BuildSliderRow(
        this, brush_layout, "Tamanho (px):", 0, 1000, BrushSizeToSlider(params_.size),
        label_size_val_, [this](int v) { OnSizeChanged(v); }, &size_row);
    tool_panel_rows_.push_back({BrushParamId::Size, size_row});

    struct SliderSpec {
        const char* title;
        int min_v;
        int max_v;
        double BrushParams::* field;
        double scale;
        QSlider** slider_out;
        QLabel** label_out;
        BrushParamId pid;
    };

    const SliderSpec specs[] = {
        {"Tam. Mínimo (%):", 0, 100, &BrushParams::min_size_ratio, 0.01, &slider_min_size_, &label_min_size_val_, BrushParamId::MinSize},
        {"Densidade (%):", 0, 100, &BrushParams::density, 0.01, &slider_density_, &label_density_val_, BrushParamId::Density},
        {"Dens. Mínima (%):", 0, 100, &BrushParams::min_density_ratio, 0.01, &slider_min_density_, &label_min_density_val_, BrushParamId::MinDensity},
        {"Dureza da Borda (%):", 0, 100, &BrushParams::hardness, 0.01, &slider_hardness_, &label_hardness_val_, BrushParamId::Hardness},
        {"Espaçamento (%):", 1, 200, &BrushParams::spacing, 0.01, &slider_spacing_, &label_spacing_val_, BrushParamId::Spacing},
        {"Ângulo da Ponta (°):", 0, 360, &BrushParams::tip_angle_deg, 1.0, &slider_angle_, &label_angle_val_, BrushParamId::TipAngle},
        {"Mistura de Cor (%):", 0, 100, &BrushParams::color_blending, 0.01, &slider_blend_, &label_blend_val_, BrushParamId::Blend},
        {"Diluição em Água (%):", 0, 100, &BrushParams::dilution, 0.01, &slider_dilution_, &label_dilution_val_, BrushParamId::Dilution},
        {"Persistência (%):", 0, 100, &BrushParams::persistence, 0.01, &slider_persistence_, &label_persistence_val_, BrushParamId::Persistence}
    };

    for (const auto& s : specs) {
        const int initial_v = static_cast<int>(std::round((params_.*(s.field)) / s.scale));
        QWidget* row = nullptr;
        *(s.slider_out) = ToolPanelSections::BuildSliderRow(
            this,
            brush_layout,
            s.title,
            s.min_v,
            s.max_v,
            initial_v,
            *(s.label_out),
            [this, field = s.field, label_ptr = s.label_out, scale = s.scale](int v) {
                ApplyScaledParam(field, *label_ptr, v, scale);
            },
            &row);
        tool_panel_rows_.push_back({s.pid, row});
    }
}

void ToolPanelWidget::SetSelectionSource(BrushSelectionSource source) {
    if (brush_palette_) {
        brush_palette_->SetSelectionSource(std::move(source));
    }
}

void ToolPanelWidget::ApplyScaledParam(
    double BrushParams::* field,
    QLabel* label,
    int value,
    double scale) {
    params_.*field = static_cast<double>(value) * scale;
    if (label) {
        label->setText(QString::number(value));
    }
    if (!is_syncing_ui_) {
        PersistActiveParams();
        emit paramsChanged(params_);
    }
}

void ToolPanelWidget::SetBrushStateStore(BrushStateStore* store) {
    state_store_ = store;
    loaded_keys_.clear();
    if (!state_store_ || !state_store_->IsOpen()) return;
    if (active_preset_id_.empty()) {
        ToolPanelStateSync::HydrateTool(palette_.ActiveToolId(), palette_, state_store_, loaded_keys_);
        palette_.SelectTool(palette_.ActiveToolId());
        params_ = palette_.ActiveBrushParams();
        params_.stabilizer = static_cast<StabilizerLevel>(combo_stabilizer_->currentIndex());
        SyncAllSlidersToParams();
    }
}

bool ToolPanelWidget::RestoreSelection(ToolId id, const std::string& preset_id) {
    if (!preset_id.empty() && brush_palette_ && brush_palette_->SelectPresetById(preset_id)) {
        return true;
    }
    // Restauração de sessão/camada é exata: não passa pela memória de categoria.
    SelectToolExact(id);
    return true;
}

double ToolPanelWidget::SliderToBrushSize(int val) {
    const double t = std::clamp(val, 0, 1000) / 1000.0;
    return 0.5 * std::pow(10000.0, t);
}

int ToolPanelWidget::BrushSizeToSlider(double sz) {
    sz = std::clamp(sz, 0.5, 5000.0);
    const double t = std::log10(sz / 0.5) / 4.0;
    return std::clamp(static_cast<int>(std::round(t * 1000.0)), 0, 1000);
}

void ToolPanelWidget::SyncAllSlidersToParams() {
    is_syncing_ui_ = true;
    slider_size_->blockSignals(true);
    slider_size_->setValue(BrushSizeToSlider(params_.size));
    slider_size_->blockSignals(false);
    label_size_val_->setText(params_.size < 10.0
                                 ? QString::number(params_.size, 'f', 1)
                                 : QString::number(static_cast<int>(std::round(params_.size))));

    slider_min_size_->setValue(static_cast<int>(std::round(params_.min_size_ratio * 100.0)));
    slider_density_->setValue(static_cast<int>(std::round(params_.density * 100.0)));
    slider_min_density_->setValue(static_cast<int>(std::round(params_.min_density_ratio * 100.0)));
    slider_hardness_->setValue(static_cast<int>(std::round(params_.hardness * 100.0)));
    slider_spacing_->setValue(static_cast<int>(std::round(params_.spacing * 100.0)));
    slider_angle_->setValue(static_cast<int>(std::round(params_.tip_angle_deg)));
    slider_blend_->setValue(static_cast<int>(std::round(params_.color_blending * 100.0)));
    slider_dilution_->setValue(static_cast<int>(std::round(params_.dilution * 100.0)));
    slider_persistence_->setValue(static_cast<int>(std::round(params_.persistence * 100.0)));
    mix_controls_.Sync(params_);
    is_syncing_ui_ = false;
}

void ToolPanelWidget::UpdateContainerVisibility(ToolId id, bool is_preset) {
    const bool is_move = (!is_preset && GetToolCategory(id) == ToolCategory::Move);
    const bool is_brush = is_preset || ToolPanelStateSync::IsBrushLikeTool(id);
    if (brush_controls_container_) {
        brush_controls_container_->setVisible(is_brush);
    }
    if (move_controls_container_) {
        move_controls_container_->setVisible(is_move);
    }
    if (selection_controls_container_) {
        const bool is_selection = (!is_preset && IsSelectionTool(id));
        selection_controls_container_->setVisible(is_selection);
    }
    if (linework_controls_container_) {
        linework_controls_container_->setVisible(!is_preset && IsLineworkTool(id));
    }
    ShowBucketSectionFor(id, is_preset);
}

void ToolPanelWidget::PersistActiveParams() {
    ToolPanelStateSync::Persist(palette_, active_preset_id_, params_, state_store_, is_syncing_ui_);
}

void ToolPanelWidget::SetBrushParams(const BrushParams& p) {
    params_ = p;
    SyncAllSlidersToParams();
    PersistActiveParams();
}

void ToolPanelWidget::SetColors(Color32 primary, Color32 secondary, bool transparent) {
    if (tool_strip_) {
        tool_strip_->SetColors(primary, secondary, transparent);
    }
}

void ToolPanelWidget::ToggleEraser() {
    if (vector_mode_) {
        ToggleLineworkEraser();
        return;
    }
    const ToolId cur = CurrentToolId();
    if (cur == ToolId::Eraser) {
        const auto* preset = last_drawing_preset_idx_ >= 0
            ? BrushManager::Instance().GetPreset(static_cast<size_t>(last_drawing_preset_idx_))
            : nullptr;
        if (preset && brush_palette_) {
            brush_palette_->SelectPreset(last_drawing_preset_idx_);
        } else {
            // Restauração exata do que estava ativo antes do E, não o último item da categoria.
            last_drawing_preset_idx_ = -1;
            SelectToolExact(last_drawing_tool_id_);
        }
    } else {
        last_drawing_tool_id_ = cur;
        last_drawing_preset_idx_ = brush_palette_ ? brush_palette_->ActivePresetIdx() : -1;
        brush_palette_->SelectTool(ToolId::Eraser);
    }
}

void ToolPanelWidget::OnToolSelected(ToolId id) {
    active_preset_id_.clear();
    if (id != ToolId::Eraser) {
        last_drawing_tool_id_ = id;
        last_drawing_preset_idx_ = -1;
    }
    if (tool_strip_) {
        tool_strip_->SetActiveTool(id);
    }
    if (IsLineworkTool(id)) {
        last_linework_tool_ = id;
    }
    ToolPanelStateSync::HydrateTool(id, palette_, state_store_, loaded_keys_);
    palette_.SelectTool(id);
    params_ = palette_.ActiveBrushParams();
    params_.stabilizer = static_cast<StabilizerLevel>(combo_stabilizer_->currentIndex());
    SyncAllSlidersToParams();
    UpdateContainerVisibility(id, false);
    ApplyToolPanelVisibility({});
    RememberCategorySelection(id, -1);

    emit toolChanged(id);
    emit paramsChanged(params_);
}

void ToolPanelWidget::OnPresetSelected(const BrushPreset& preset) {
    const ToolCategory topic = preset.tool_category;
    const ToolId topic_tool = GetDefaultToolForCategory(topic);
    active_preset_id_ = ToolPanelStateSync::ResolvePresetKeyId(preset);
    // Preset de borracha não vira "último traço": o E deve voltar ao pincel/caneta anterior.
    if (topic != ToolCategory::Eraser) {
        last_drawing_tool_id_ = topic_tool;
        last_drawing_preset_idx_ = brush_palette_ ? brush_palette_->ActivePresetIdx() : -1;
    }
    RememberCategorySelection(topic_tool, brush_palette_ ? brush_palette_->ActivePresetIdx() : -1, topic);
    if (tool_strip_) {
        tool_strip_->SetActiveCategory(topic);
    }
    ToolPanelStateSync::HydratePreset(preset, palette_, state_store_, loaded_keys_);
    if (const auto* working = palette_.FindPresetParams(active_preset_id_)) {
        params_ = *working;
    } else {
        params_ = preset.params;
    }
    params_.stabilizer = static_cast<StabilizerLevel>(combo_stabilizer_->currentIndex());
    SyncAllSlidersToParams();
    UpdateContainerVisibility(topic_tool, true);
    ApplyToolPanelVisibility(preset.tool_panel_hidden);

    emit toolChanged(topic_tool);
    emit paramsChanged(params_);
}

void ToolPanelWidget::OnPresetModified(const BrushPreset& preset) {
    active_preset_id_ = ToolPanelStateSync::ResolvePresetKeyId(preset);
    params_ = preset.params;
    params_.stabilizer = static_cast<StabilizerLevel>(combo_stabilizer_->currentIndex());
    SyncAllSlidersToParams();
    PersistActiveParams();
    ApplyToolPanelVisibility(preset.tool_panel_hidden);
    emit paramsChanged(params_);
}

void ToolPanelWidget::OnSizePresetClicked(double size) {
    params_.size = size;
    slider_size_->blockSignals(true);
    slider_size_->setValue(BrushSizeToSlider(size));
    slider_size_->blockSignals(false);
    label_size_val_->setText(size < 10.0 ? QString::number(size, 'f', 1)
                                         : QString::number(static_cast<int>(std::round(size))));
    PersistActiveParams();
    emit paramsChanged(params_);
}

void ToolPanelWidget::OnSizeChanged(int value) {
    double sz = SliderToBrushSize(value);
    if (sz < 10.0) {
        sz = std::round(sz * 10.0) / 10.0;
        label_size_val_->setText(QString::number(sz, 'f', 1));
    } else {
        sz = std::round(sz);
        label_size_val_->setText(QString::number(static_cast<int>(sz)));
    }
    params_.size = sz;
    if (!is_syncing_ui_) {
        PersistActiveParams();
        emit paramsChanged(params_);
    }
}

void ToolPanelWidget::SetStabilizerLevel(int level) {
    if (combo_stabilizer_ && level >= 0 && level < combo_stabilizer_->count()) {
        if (combo_stabilizer_->currentIndex() != level) {
            combo_stabilizer_->setCurrentIndex(level);
        }
    }
}

void ToolPanelWidget::OnStabilizerChanged(int index) {
    params_.stabilizer = static_cast<StabilizerLevel>(index);
    PersistActiveParams();
    emit paramsChanged(params_);
    emit stabilizerChanged(index);
}

} // namespace Draw
