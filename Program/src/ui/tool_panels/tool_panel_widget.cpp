#include "tool_panel_widget.hpp"
#include "tool_panel_page.hpp"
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

    auto* scroll_area = new ContentSizedScrollArea(this);
    scroll_area->setWidgetResizable(true);
    scroll_area->setFrameShape(QFrame::NoFrame);

    auto* content_widget = new QWidget(scroll_area);
    auto* main_layout = new QVBoxLayout(content_widget);
    content_layout_ = main_layout;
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
    // F40b: os favoritos da paleta são os atalhos da barra; marcar num lugar marca no outro.
    brush_palette_->SetFavoriteIdsSource([this]() { return tool_strip_->Favorites(); });
    connect(tool_strip_, &ToolStripWidget::favoritesChanged, brush_palette_, &BrushPaletteWidget::OnFavoritesChanged);
    connect(brush_palette_, &BrushPaletteWidget::favoriteToggled, this, [this](const QString& id, bool favorite) {
        if (favorite) {
            tool_strip_->PlaceFavorite(id, /*insert_at=*/-1);
        } else {
            tool_strip_->RemoveFavorite(id);
        }
    });
    connect(brush_palette_, &BrushPaletteWidget::presetUsed, this, &ToolPanelWidget::presetUsed);
    // F40c: a prévia da paleta acompanha os sliders; sobre outro pincel, mostra como ele viria.
    connect(this, &ToolPanelWidget::paramsChanged, brush_palette_, &BrushPaletteWidget::SetPreviewParams);
    connect(brush_palette_, &BrushPaletteWidget::previewShownChanged, this,
            &ToolPanelWidget::brushPreviewShownChanged);
    brush_palette_->SetPresetParamsSource([this](const BrushPreset& preset) {
        return ToolPanelStateSync::PeekPreset(preset, palette_, state_store_);
    });

    connect(tool_strip_, &ToolStripWidget::categorySelected, brush_palette_, &BrushPaletteWidget::SetCategoryFilter);
    // Pelo SelectTool: o botão da faixa volta ao último item da categoria (memória de seleção).
    connect(tool_strip_, &ToolStripWidget::toolSelected, this, &ToolPanelWidget::SelectTool);
    // F34a: soltar um pincel na faixa muda a sub-ferramenta dele na paleta.
    connect(tool_strip_, &ToolStripWidget::presetDroppedOnCategory,
            brush_palette_, &BrushPaletteWidget::MovePresetToCategory);
    // F34c: clicar um atalho escolhe a sub-ferramenta + pincel; a lista acompanha o que foi
    // criado/importado/duplicado/apagado e as mudanças de nome/ícone.
    connect(tool_strip_, &ToolStripWidget::favoriteSelected,
            this, &ToolPanelWidget::OnFavoriteSelected);
    // F34f: "Configurações do Pincel..." no menu do atalho abre o editor (mesmo caminho da paleta).
    connect(tool_strip_, &ToolStripWidget::editFavoriteRequested, this,
            [this](const QString& preset_id) {
                if (!brush_palette_ || !brush_palette_->EditPresetById(preset_id.toStdString())) {
                    if (tool_strip_) {
                        tool_strip_->RefreshFavorites();   // pincel apagado desde o atalho
                    }
                }
            });
    connect(brush_palette_, &BrushPaletteWidget::presetsChanged,
            tool_strip_, &ToolStripWidget::RefreshFavorites);
    connect(brush_palette_, &BrushPaletteWidget::brushPresetModified, tool_strip_,
            [this](const BrushPreset&) { tool_strip_->RefreshFavorites(); });

    SetupBrushControls(main_layout);
    // As opções das outras ferramentas moram no Básico: num painel próprio, ele mostra os controles
    // do pincel ou as opções da ferramenta ativa.
    QVBoxLayout* options_layout = Page(ToolPanelPart::Basic)->ContentLayout();

    move_controls_container_ = ToolPanelSections::BuildMoveOptions(
        this, options_layout, [this](int dx, int dy) {
            emit moveNudgeRequested(dx, dy);
        });

    linework_controls_container_ = ToolPanelSections::BuildLineworkOptions(
        this, options_layout, kLineworkDefaultWeightSliderPx, [this](int weight_px) {
            emit lineworkWeightChanged(weight_px);
        },
        [this](const LineworkEraserSettings& eraser) { emit lineworkEraserChanged(eraser); });

    selection_controls_container_ = ToolPanelSections::BuildSelectionOptions(
        this, options_layout, /*initial_filled=*/false,
        [this](bool filled) { emit selectionFillChanged(filled); },
        [this](bool expand) { emit selectionMorphRequested(expand); });

    bucket_controls_ = ToolPanelSections::BuildBucketOptions(this, options_layout, [this]() {
        OnBucketControlsChanged();
    });
    guide_controls_ = ToolPanelSections::BuildGuideOptions(
        this, options_layout, [this](GuideKind kind) { emit guideKindChanged(kind); },
        [this](bool all) { emit rulerRemovalRequested(all); },
        [this](const SymmetrySettings& settings) { emit symmetryChanged(settings); },
        [this](bool add) { emit looseLineRequested(add); });
    liquify_controls_ = ToolPanelSections::BuildLiquifyOptions(
        this, options_layout, [this]() { emit liquifyBrushChanged(liquify_controls_.Read()); },
        [this](LiquifyTargets targets) { emit liquifyTargetsChanged(targets); },
        [this](double amount) { emit liquifyAdjustRequested(amount); },
        [this](LiquifyCommand command) { emit liquifyCommandRequested(command); });

    shape_controls_ = ToolPanelSections::BuildShapeOptions(
        this, options_layout, [this]() { emit shapeSettingsChanged(shape_controls_.Read()); });
    options_layout->insertWidget(0, shape_controls_.container);   // acima dos controles do pincel, que seguem à vista

    gradient_editor_ = new GradientEditor(this);
    options_layout->addWidget(gradient_editor_);
    brush_palette_->SetGradientExchange(
        [this]() { return gradient_editor_->Library().presets; },
        [this](const std::vector<GradientPreset>& presets) { return gradient_editor_->AddPresets(presets); });

    trailing_stretch_ = new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Expanding);
    main_layout->addItem(trailing_stretch_);
    scroll_area->setWidget(content_widget);
    root_layout->addWidget(scroll_area, 1);
    // Só as opções da ferramenta inicial aparecem (antes da primeira troca, todas apareciam).
    UpdateContainerVisibility(palette_.ActiveToolId(), false);
}

void ToolPanelWidget::SetSelectionSource(BrushSelectionSource source) {
    if (brush_palette_) {
        brush_palette_->SetSelectionSource(std::move(source));
    }
}

void ToolPanelWidget::ApplyScaledParam(
    double BrushParams::* field,
    QLineEdit* label,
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
    if (id == ToolId::Shape) {   // F54: o preset guardado é o pincel com que ela desenha
        shape_brush_.preset_id = preset_id;
        SelectToolExact(id);
        return true;
    }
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
    stroke_area_controls_.Sync(params_);
    is_syncing_ui_ = false;
}

void ToolPanelWidget::PersistActiveParams() {
    ToolPanelStateSync::Persist(palette_, active_preset_id_, params_, state_store_, is_syncing_ui_);
}

void ToolPanelWidget::SetBrushParams(const BrushParams& p) {
    params_ = p;
    brush_palette_->SetPreviewParams(params_);
    SyncAllSlidersToParams();
    PersistActiveParams();
}

void ToolPanelWidget::SetColors(Color32 primary, Color32 secondary, bool transparent) {
    if (tool_strip_) {
        tool_strip_->SetColors(primary, secondary, transparent);
    }
    gradient_editor_->SetColors(transparent ? Color32(primary.r, primary.g, primary.b, 0) : primary, secondary);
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
        tool_strip_->SetActivePresetId(QString());
    }
    if (IsLineworkTool(id)) {
        last_linework_tool_ = id;
    }
    std::vector<BrushParamId> hidden = HiddenRowsOfFixedTool(id);
    if (id == ToolId::Shape) {
        hidden = LoadShapeBrush();   // F54: desenha com o último pincel
    } else {
        ToolPanelStateSync::HydrateTool(id, palette_, state_store_, loaded_keys_);
        palette_.SelectTool(id);
        params_ = palette_.ActiveBrushParams();
        RememberShapeBrush(id, {});
    }
    params_.stabilizer = static_cast<StabilizerLevel>(combo_stabilizer_->currentIndex());
    SyncAllSlidersToParams();
    UpdateContainerVisibility(id, false);
    ApplyToolPanelVisibility(hidden);
    RememberCategorySelection(id, -1);

    emit toolChanged(id);
    emit paramsChanged(params_);
}

void ToolPanelWidget::OnPresetSelected(const BrushPreset& preset) {
    const ToolCategory topic = preset.tool_category;
    const ToolId topic_tool = GetDefaultToolForCategory(topic);
    active_preset_id_ = ToolPanelStateSync::ResolvePresetKeyId(preset);
    RememberShapeBrush(topic_tool, active_preset_id_);
    // Preset de borracha não vira "último traço": o E deve voltar ao pincel/caneta anterior.
    if (topic != ToolCategory::Eraser) {
        last_drawing_tool_id_ = topic_tool;
        last_drawing_preset_idx_ = brush_palette_ ? brush_palette_->ActivePresetIdx() : -1;
    }
    RememberCategorySelection(topic_tool, brush_palette_ ? brush_palette_->ActivePresetIdx() : -1, topic);
    if (tool_strip_) {
        tool_strip_->SetActiveCategory(topic);
        tool_strip_->SetActivePresetId(QString::fromStdString(active_preset_id_));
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

void ToolPanelWidget::OnFavoriteSelected(const QString& preset_id) {
    if (brush_palette_ && brush_palette_->SelectPresetById(preset_id.toStdString())) {
        return;   // SelectPreset emite brushPresetSelected -> OnPresetSelected (tópico + painel)
    }
    // Pincel apagado desde que o atalho foi criado: a faixa poda e avisa as preferências.
    if (tool_strip_) {
        tool_strip_->RefreshFavorites();
    }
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
