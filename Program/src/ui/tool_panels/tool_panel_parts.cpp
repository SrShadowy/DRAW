// Partes do pincel no painel de ferramentas: Estabilizador (com os tamanhos rápidos), Básico
// (tamanho, densidade e dureza) e Mais (o resto). Cada uma é uma ToolPanelPage que a janela
// principal pode tirar daqui para um painel próprio (DetachPart).
#include "tool_panel_widget.hpp"
#include "tool_panel_page.hpp"
#include "tool_panel_sections.hpp"
#include "../common/ui_text.hpp"
#include <QSpacerItem>
#include <QVBoxLayout>
#include <cmath>

namespace Draw {

namespace {

constexpr int kDefaultStabilizerIndex = 5;
constexpr const char* kNoBrushOptionsText = QT_TRANSLATE_NOOP("Draw::UiText", "Sem opções de pincel para esta ferramenta.");

} // namespace

void ToolPanelWidget::SetupBrushControls(QVBoxLayout* main_layout) {
    for (auto& page : pages_) {
        page = new ToolPanelPage(UiText::tr(kNoBrushOptionsText), this);
        main_layout->addWidget(page);
    }
    QVBoxLayout* stabilizer_l = Page(ToolPanelPart::Stabilizer)->ContentLayout();
    combo_stabilizer_ = ToolPanelSections::BuildStabilizerRow(
        this,
        stabilizer_l,
        kDefaultStabilizerIndex,
        [this](int index) {
            OnStabilizerChanged(index);
        });

    ToolPanelSections::BuildSizePresets(this, stabilizer_l, [this](double size) {
        OnSizePresetClicked(size);
    });

    QVBoxLayout* more_l = Page(ToolPanelPart::More)->ContentLayout();
    // No Básico os controles do pincel ficam numa caixa: as opções das outras ferramentas dividem
    // o mesmo painel (SetupUI) e aparecem quando a caixa some.
    brush_basic_box_ = new QWidget(this);
    auto* basic_l = new QVBoxLayout(brush_basic_box_);
    basic_l->setContentsMargins(0, 0, 0, 0);
    basic_l->setSpacing(Page(ToolPanelPart::Basic)->ContentLayout()->spacing());
    Page(ToolPanelPart::Basic)->ContentLayout()->addWidget(brush_basic_box_);
    SetupBrushSliders(basic_l, more_l);
    mix_controls_ = ToolPanelSections::BuildMixOptions(
        this, more_l,
        [this](ColorMixMode mode) {
            params_.mix_mode = mode;
            PersistActiveParams();
            emit paramsChanged(params_);
        },
        [this](int value) { ApplyScaledParam(&BrushParams::smudge_paint, mix_controls_.paint_value, value, 0.01); });
    const auto stroke_area_changed = [this]() {
        stroke_area_controls_.Sync(params_);
        PersistActiveParams();
        emit paramsChanged(params_);
    };
    stroke_area_controls_ = ToolPanelSections::BuildStrokeAreaOptions(
        this, more_l,
        [this, stroke_area_changed](bool on) {
            params_.stay_in_area = on;
            stroke_area_changed();
        },
        [this, stroke_area_changed](int gap_px) {
            params_.area_gap_px = gap_px;
            stroke_area_changed();
        });
    SyncAllSlidersToParams();
}

void ToolPanelWidget::SetupBrushSliders(QVBoxLayout* basic_layout, QVBoxLayout* more_layout) {
    QWidget* size_row = nullptr;
    slider_size_ = ToolPanelSections::BuildSliderRow(
        this, basic_layout, UiText::tr("Tamanho (px):"), 0, 1000, BrushSizeToSlider(params_.size),
        label_size_val_, [this](int v) { OnSizeChanged(v); }, &size_row,
        [this](const QString& text) { return OnSizeTyped(text); });
    tool_panel_rows_.push_back({BrushParamId::Size, size_row});

    struct SliderSpec {
        const char* title;
        int min_v;
        int max_v;
        double BrushParams::* field;
        double scale;
        QSlider** slider_out;
        QLineEdit** label_out;
        BrushParamId pid;
        ToolPanelPart part;
    };

    constexpr ToolPanelPart kBasic = ToolPanelPart::Basic;
    constexpr ToolPanelPart kMore = ToolPanelPart::More;
    const SliderSpec specs[] = {
        {QT_TRANSLATE_NOOP("Draw::UiText", "Tam. Mínimo (%):"), 0, 100, &BrushParams::min_size_ratio, 0.01, &slider_min_size_, &label_min_size_val_, BrushParamId::MinSize, kBasic},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Densidade (%):"), 0, 100, &BrushParams::density, 0.01, &slider_density_, &label_density_val_, BrushParamId::Density, kBasic},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Dens. Mínima (%):"), 0, 100, &BrushParams::min_density_ratio, 0.01, &slider_min_density_, &label_min_density_val_, BrushParamId::MinDensity, kBasic},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Dureza da Borda (%):"), 0, 100, &BrushParams::hardness, 0.01, &slider_hardness_, &label_hardness_val_, BrushParamId::Hardness, kBasic},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Espaçamento (%):"), 1, 200, &BrushParams::spacing, 0.01, &slider_spacing_, &label_spacing_val_, BrushParamId::Spacing, kMore},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Ângulo da Ponta (°):"), 0, 360, &BrushParams::tip_angle_deg, 1.0, &slider_angle_, &label_angle_val_, BrushParamId::TipAngle, kMore},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Mistura de Cor (%):"), 0, 100, &BrushParams::color_blending, 0.01, &slider_blend_, &label_blend_val_, BrushParamId::Blend, kMore},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Diluição em Água (%):"), 0, 100, &BrushParams::dilution, 0.01, &slider_dilution_, &label_dilution_val_, BrushParamId::Dilution, kMore},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Persistência (%):"), 0, 100, &BrushParams::persistence, 0.01, &slider_persistence_, &label_persistence_val_, BrushParamId::Persistence, kMore}
    };

    for (const auto& s : specs) {
        const int initial_v = static_cast<int>(std::round((params_.*(s.field)) / s.scale));
        QWidget* row = nullptr;
        *(s.slider_out) = ToolPanelSections::BuildSliderRow(
            this,
            s.part == kBasic ? basic_layout : more_layout,
            UiText::tr(s.title),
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

QWidget* ToolPanelWidget::DetachPart(ToolPanelPart part) {
    ToolPanelPage* page = Page(part);
    if (!page || page->IsDetached()) {
        return nullptr;
    }
    content_layout_->removeWidget(page);
    // Sem as partes embaixo, a lista de pincéis ocupa o que sobra: o tamanho dela passa a ser o
    // do painel, que o usuário ajusta arrastando a borda entre os painéis.
    if (trailing_stretch_) {
        content_layout_->removeItem(trailing_stretch_);
        delete trailing_stretch_;
        trailing_stretch_ = nullptr;
        content_layout_->setStretchFactor(brush_palette_, 1);
        brush_palette_->SetGridStretch(true);
    }
    return page->DetachIntoScrollArea();
}

ToolStripWidget* ToolPanelWidget::DetachToolStrip() {
    if (tool_strip_ && tool_strip_->parentWidget() == this) {
        layout()->removeWidget(tool_strip_);
        tool_strip_->setParent(nullptr);
    }
    return tool_strip_;
}

} // namespace Draw
