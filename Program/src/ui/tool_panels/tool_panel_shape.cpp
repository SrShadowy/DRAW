// F54 — Propriedades [Formas] e o pincel que a ferramenta usa: o último escolhido (ferramenta de pincel
// ou preset). As linhas do pincel no painel continuam sendo as dele.
#include "tool_panel_sections.hpp"
#include "tool_panel_state_sync.hpp"
#include "tool_panel_widget.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/ui_text.hpp"
#include "../brush/brush_display_name.hpp"
#include <QHBoxLayout>
#include <QSpinBox>

namespace Draw {

ToolPanelSections::ShapeControls ToolPanelSections::BuildShapeOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    const std::function<void()>& on_changed) {
    const auto& panel_m = Theme::Active().metrics.panel;
    ShapeControls controls;
    controls.container = new QWidget(owner);
    auto* layout = new QVBoxLayout(controls.container);
    layout->setContentsMargins(panel_m.size_preset_spacing_px, panel_m.panel_margin_px,
                               panel_m.size_preset_spacing_px, panel_m.panel_margin_px);
    layout->setSpacing(panel_m.panel_spacing_px + 1);
    auto* title = new QLabel(UiText::tr("Propriedades [Formas]"), controls.container);
    LiveTheme::Style(*title, []() { return ThemeProject::ToolPanelTheme::MoveTitleStyle(); });
    layout->addWidget(title);

    const ShapeSettings defaults;
    auto* kind_row = new QHBoxLayout();
    kind_row->addWidget(new QLabel(UiText::tr("Forma:"), controls.container));
    controls.kind = new QComboBox(controls.container);
    controls.kind->addItem(UiText::tr("Linha"), static_cast<int>(ShapeKind::Line));
    controls.kind->addItem(UiText::tr("Retângulo"), static_cast<int>(ShapeKind::Rectangle));
    controls.kind->addItem(UiText::tr("Retângulo arredondado"), static_cast<int>(ShapeKind::RoundedRectangle));
    controls.kind->addItem(UiText::tr("Elipse"), static_cast<int>(ShapeKind::Ellipse));
    controls.kind->addItem(UiText::tr("Triângulo"), static_cast<int>(ShapeKind::Triangle));
    controls.kind->addItem(UiText::tr("Losango"), static_cast<int>(ShapeKind::Diamond));
    controls.kind->addItem(UiText::tr("Polígono"), static_cast<int>(ShapeKind::Polygon));
    controls.kind->addItem(UiText::tr("Estrela"), static_cast<int>(ShapeKind::Star));
    controls.kind->addItem(UiText::tr("Seta"), static_cast<int>(ShapeKind::Arrow));
    controls.kind->addItem(UiText::tr("Coração"), static_cast<int>(ShapeKind::Heart));
    controls.kind->setCurrentIndex(controls.kind->findData(static_cast<int>(defaults.kind)));
    kind_row->addWidget(controls.kind, 1);
    layout->addLayout(kind_row);

    controls.points_row = new QWidget(controls.container);
    auto* points_layout = new QHBoxLayout(controls.points_row);
    points_layout->setContentsMargins(0, 0, 0, 0);
    auto* points_label = new QLabel(controls.points_row);
    points_layout->addWidget(points_label);
    controls.points = new QSpinBox(controls.points_row);
    controls.points->setRange(kMinShapePoints, kMaxShapePoints);
    controls.points->setValue(defaults.points);
    points_layout->addWidget(controls.points, 1);
    controls.points_row->setVisible(ShapeUsesPoints(defaults.kind));
    layout->addWidget(controls.points_row);

    controls.paint_row = new QWidget(controls.container);
    auto* paint_layout = new QHBoxLayout(controls.paint_row);
    paint_layout->setContentsMargins(0, 0, 0, 0);
    paint_layout->addWidget(new QLabel(UiText::tr("Pintar:"), controls.paint_row));
    controls.paint = new QComboBox(controls.paint_row);
    controls.paint->addItem(UiText::tr("Contorno"), static_cast<int>(ShapePaint::Outline));
    controls.paint->addItem(UiText::tr("Preenchimento"), static_cast<int>(ShapePaint::Fill));
    controls.paint->addItem(UiText::tr("Contorno e preenchimento"), static_cast<int>(ShapePaint::Both));
    controls.paint->setToolTip(UiText::tr("O contorno usa o pincel e a cor principal. Só o preenchimento usa a cor\n"
                               "principal; com os dois, o preenchimento usa a cor secundária."));
    paint_layout->addWidget(controls.paint, 1);
    layout->addWidget(controls.paint_row);

    controls.from_center = new QCheckBox(UiText::tr("Começar pelo centro"), controls.container);
    layout->addWidget(controls.from_center);

    const ShapeControls shown = controls;
    const auto changed = [shown, points_label, on_changed]() {
        const ShapeKind kind = shown.Read().kind;
        shown.paint_row->setVisible(kind != ShapeKind::Line);   // linha não tem dentro
        shown.points_row->setVisible(ShapeUsesPoints(kind));
        points_label->setText(kind == ShapeKind::Star ? UiText::tr("Pontas:") : UiText::tr("Lados:"));
        on_changed();
    };
    for (QComboBox* combo : {controls.kind, controls.paint}) {
        QObject::connect(combo, &QComboBox::currentIndexChanged, owner, changed);
    }
    QObject::connect(controls.points, &QSpinBox::valueChanged, owner, changed);
    QObject::connect(controls.from_center, &QCheckBox::toggled, owner, changed);

    controls.brush = new QLabel(controls.container);
    controls.brush->setTextFormat(Qt::PlainText);
    layout->addWidget(controls.brush);
    auto* description = new QLabel(
        UiText::tr("Arraste no canvas e solte para desenhar com o pincel acima, o último que você usou. A tecla de "
        "manter a proporção (Shift) faz quadrado, círculo e forma regular, ou linha e seta de 15 em 15 graus. Esc cancela."),
        controls.container);
    description->setWordWrap(true);
    LiveTheme::Style(*description, []() { return ThemeProject::ToolPanelTheme::MoveDescriptionStyle(); });
    layout->addWidget(description);

    parent_layout->addWidget(controls.container);
    controls.container->setVisible(false);
    return controls;
}

ShapeSettings ToolPanelSections::ShapeControls::Read() const {
    ShapeSettings settings;
    settings.kind = static_cast<ShapeKind>(kind->currentData().toInt());
    settings.paint = static_cast<ShapePaint>(paint->currentData().toInt());
    settings.points = points->value();
    settings.from_center = from_center->isChecked();
    return settings;
}

// A borracha não vira o pincel das formas: o E liga e desliga no meio do trabalho. Para apagar com uma
// forma há a cor transparente.
void ToolPanelWidget::RememberShapeBrush(ToolId tool, const std::string& preset_id) {
    const ToolCategory category = GetToolCategory(tool);
    if (IsPresetToolCategory(category) && category != ToolCategory::Eraser) {
        shape_brush_ = {tool, preset_id};
    }
}

std::vector<BrushParamId> ToolPanelWidget::LoadShapeBrush() {
    std::vector<BrushParamId> hidden;
    QString name = BrushPaletteWidget::GetToolShortName(shape_brush_.tool);
    const BrushPreset* preset = nullptr;
    for (size_t i = 0; i < BrushManager::Instance().PresetCount() && !shape_brush_.preset_id.empty(); ++i) {
        const BrushPreset* candidate = BrushManager::Instance().GetPreset(i);
        if (candidate && ToolPanelStateSync::ResolvePresetKeyId(*candidate) == shape_brush_.preset_id) {
            preset = candidate;
            break;
        }
    }
    active_preset_id_.clear();
    ToolPanelStateSync::HydrateTool(shape_brush_.tool, palette_, state_store_, loaded_keys_);
    palette_.SelectTool(shape_brush_.tool);   // mexer no tamanho aqui vale para o próprio pincel
    params_ = palette_.ActiveBrushParams();
    if (preset) {   // pincel apagado: fica a ferramenta dele
        active_preset_id_ = shape_brush_.preset_id;
        ToolPanelStateSync::HydratePreset(*preset, palette_, state_store_, loaded_keys_);
        params_ = *palette_.FindPresetParams(active_preset_id_);
        hidden = preset->tool_panel_hidden;
        name = BrushDisplayName(*preset);
    }
    shape_controls_.brush->setText(UiText::tr("Pincel: ") + name);
    return hidden;
}

} // namespace Draw
