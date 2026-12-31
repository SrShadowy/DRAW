#include "tool_options.hpp"

#include "../brush/brush_icon_factory.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "../tool_panels/tool_panel_state_sync.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
#include <QBoxLayout>
#include <QComboBox>
#include <QEvent>
#include <QLabel>
#include <QToolButton>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kToolIconPx = 20;
constexpr int kSpacingPx = 2;
constexpr int kComboWidthPx = 136;
constexpr int kSliderWidthPx = 130;
constexpr int kHintMarginPx = 8;

bool PaintsWithBrush(ToolId tool) {
    return ToolPanelStateSync::IsBrushLikeTool(tool) && !UsesBrushSizeOnly(tool);
}

// Escondido de propósito pelo painel. isHidden() sozinho não serve: um painel que nunca apareceu também
// responde que sim.
bool IsLeftOut(const QWidget& row) {
    return row.testAttribute(Qt::WA_WState_ExplicitShowHide) && row.isHidden();
}

std::vector<ToolSetting> FillSettings(const ToolPanelWidget& panel, ToolId tool) {
    if (tool == ToolId::Gradient) {
        return {{UiText::tr("Formato"), panel.GradientOptions()->TypeCombo()},
                {UiText::tr("Degradê"), panel.GradientOptions()->PresetCombo()}};
    }
    if (tool != ToolId::Bucket && tool != ToolId::SelectWand) {
        return {};
    }
    const auto& bucket = panel.BucketOptions();
    std::vector<ToolSetting> settings;
    if (tool == ToolId::Bucket) {
        settings.push_back({UiText::tr("Modo"), bucket.gesture});
    }
    if (!IsLeftOut(*bucket.detect_box)) {   // a forma à mão não detecta nada
        settings.push_back({UiText::tr("Detectar em"), bucket.source});
        settings.push_back({UiText::tr("Tolerância"), nullptr, bucket.tolerance, bucket.tolerance_value});
    }
    return settings;
}

std::vector<ToolSetting> LineworkSettings(const ToolPanelWidget& panel, ToolId tool) {
    const ToolPanelSections::LineworkControls linework = panel.LineworkOptions();
    switch (tool) {
    case ToolId::LineworkPen:
    case ToolId::LineworkCurve:
    case ToolId::LineworkLine:
    case ToolId::LineworkWeight:
        return {{UiText::tr("Espessura"), nullptr, linework.weight, linework.weight_value}};
    case ToolId::LineworkEraser:
        return {{UiText::tr("Borracha apaga"), linework.eraser_mode}};
    default:
        return {};
    }
}

std::vector<ToolSetting> SettingsOf(const ToolPanelWidget& panel, ToolId tool) {
    switch (GetToolCategory(tool)) {
    case ToolCategory::Selection:
    case ToolCategory::Fill:
        return FillSettings(panel, tool);
    case ToolCategory::Linework:
        return LineworkSettings(panel, tool);
    case ToolCategory::Guide:
        return {{UiText::tr("Guia"), panel.GuideKindCombo()}, {UiText::tr("Simetria"), panel.SymmetryCombo()}};
    case ToolCategory::Deform: {
        const auto& liquify = panel.LiquifyOptions();
        return {{UiText::tr("Modo"), liquify.mode},
                {UiText::tr("Força"), nullptr, liquify.strength, liquify.strength_value}};
    }
    case ToolCategory::Shape: {
        const auto& shape = panel.ShapeOptions();
        std::vector<ToolSetting> settings{{UiText::tr("Forma"), shape.kind}};
        if (!IsLeftOut(*shape.paint_row)) {   // a linha não tem dentro
            settings.push_back({UiText::tr("Pintar"), shape.paint});
        }
        return settings;
    }
    default:
        return {};
    }
}

QString HintOf(ToolId tool) {
    if (tool == ToolId::Move) {
        return UiText::tr("Arraste no desenho para mover a camada");
    }
    return tool == ToolId::Eyedropper ? UiText::tr("Clique no desenho para pegar a cor") : QString();
}

// As demais (mão, zoom, conta-gotas) não têm nada no painel.
bool HasPanelOptions(ToolId tool) {
    const ToolCategory category = GetToolCategory(tool);
    return category != ToolCategory::Navigation && category != ToolCategory::Eyedropper && tool != ToolId::Crop;
}

} // namespace

bool PieceFitsTool(const QString& id, ToolId tool) {
    if (id == "tam") {
        return ToolPanelStateSync::IsBrushLikeTool(tool);
    }
    // A forma já sai limpa, sem estabilizador, e usa a densidade do pincel dela, que segue no painel: numa
    // tela pequena, a barra não tem lugar para isso e para as opções da forma.
    const bool strokes = PaintsWithBrush(tool) && tool != ToolId::Shape;
    if (id == "opa" || id == "suav") {
        return strokes;
    }
    if (id == "press") {
        return strokes;
    }
    if (id == "simet" || id == "guia") {
        return strokes || tool == ToolId::Ruler;   // é com a Régua que se arrumam as duas
    }
    return id != "ferr" || !strokes;   // para o pincel, a barra já tem os ajustes dele
}

ToolOptions::ToolOptions(ToolPanelWidget& panel, QWidget* parent)
    : QWidget(parent), panel_(panel), layout_(new QBoxLayout(QBoxLayout::LeftToRight, this)) {
    setObjectName(QStringLiteral("zoneToolOptions"));
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(kSpacingPx);
    connect(&panel, &ToolPanelWidget::toolChanged, this, &ToolOptions::Refresh);
    // O painel cala os controles dele quando o ajuste vem de fora; estes avisos cobrem esse caso.
    connect(&panel, &ToolPanelWidget::toolOptionsSynced, this, &ToolOptions::Refresh);
    connect(panel.GradientOptions(), &GradientEditor::changed, this, &ToolOptions::Refresh);
    // Uma escolha pode tirar ou trazer outra: "Forma à mão" dispensa a tolerância.
    connect(&panel, &ToolPanelWidget::bucketOptionsChanged, this, &ToolOptions::Refresh);
    connect(&panel, &ToolPanelWidget::shapeSettingsChanged, this, &ToolOptions::Refresh);
    Rebuild();
}

void ToolOptions::SetSingleRow(bool single_row) {
    layout_->setDirection(single_row ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
}

void ToolOptions::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange && ink_ != QColor(Theme::Active().colors.text.primary)) {
        PaintIcons();
    }
}

void ToolOptions::Refresh() {
    const ToolId tool = panel_.CurrentToolId();
    if (tool != tool_ || SettingsOf(panel_, tool) != settings_) {
        Rebuild();
        return;
    }
    SyncCombos();   // os deslizantes se acertam pelo texto do valor
}

void ToolOptions::Rebuild() {
    tool_ = panel_.CurrentToolId();
    settings_ = SettingsOf(panel_, tool_);
    siblings_.clear();
    combos_.clear();
    while (QLayoutItem* item = layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();   // pode ser o próprio botão que acabou de ser clicado
        }
        delete item;
    }
    if (PieceFitsTool(QStringLiteral("ferr"), tool_)) {
        AddSiblings();
        for (const ToolSetting& setting : settings_) {
            AddSetting(setting);
        }
        AddSelectionButtons();
        AddHint();
        AddMoreButton();
    }
    PaintIcons();
    SyncCombos();
    emit contentsChanged();
}

void ToolOptions::AddSiblings() {
    const std::vector<BrushCellWidget::Content> tools = panel_.BrushPalette().SiblingTools();
    if (tools.size() < 2) {
        return;
    }
    for (const BrushCellWidget::Content& content : tools) {
        QToolButton* button = MakeBarButton(QString(), content.display_name, this);
        button->setIconSize(QSize(kToolIconPx, kToolIconPx));
        button->setCheckable(true);
        button->setChecked(content.tool_id == tool_);
        connect(button, &QToolButton::clicked, this, [this, button, tool = content.tool_id]() {
            button->setChecked(true);   // clicar na que já está em uso não a desliga
            panel_.BrushPalette().ChooseBrush(tool, -1);
        });
        layout_->addWidget(button, 0, Qt::AlignVCenter);
        siblings_.push_back({button, content.tool_id});
    }
}

void ToolOptions::AddSetting(const ToolSetting& setting) {
    if (setting.slider) {
        QWidget* mirror = MakeSliderMirror(setting.title, *setting.slider, *setting.value, this);
        mirror->setFixedWidth(kSliderWidthPx);
        layout_->addWidget(mirror);
        return;
    }
    QWidget* mirror = MakeComboMirror(setting.title, *setting.combo, this);
    mirror->setFixedWidth(kComboWidthPx);
    mirror->setToolTip(setting.combo->toolTip());
    layout_->addWidget(mirror);
    combos_.push_back({mirror->findChild<QComboBox*>(), setting.combo});
}

void ToolOptions::AddSelectionButtons() {
    if (GetToolCategory(tool_) != ToolCategory::Selection || !settings_.empty()) {
        return;
    }
    const auto add = [this](const QString& text, const QString& hint, bool expand) {
        QToolButton* button = MakeBarButton(text, hint, this);
        connect(button, &QToolButton::clicked, &panel_,
                [this, expand]() { emit panel_.selectionMorphRequested(expand); });
        layout_->addWidget(button, 0, Qt::AlignVCenter);
    };
    add(UiText::tr("Expandir…"), UiText::tr("Cresce a borda em N pixels; pode arredondar o canto."), true);
    add(UiText::tr("Encolher…"), UiText::tr("Encolhe a borda em N pixels; pode arredondar o canto."), false);
}

void ToolOptions::AddHint() {
    const QString text = HintOf(tool_);
    if (!text.isEmpty()) {
        auto* hint = new QLabel(text, this);
        hint->setContentsMargins(kHintMarginPx, 0, kHintMarginPx, 0);
        layout_->addWidget(hint, 0, Qt::AlignVCenter);
    }
}

void ToolOptions::AddMoreButton() {
    if (!HasPanelOptions(tool_)) {
        return;
    }
    auto* button = new PieceButton(QStringLiteral("mais"), QString(), UiText::tr("Todas as opções da ferramenta"), this);
    button->setObjectName(QStringLiteral("toolOptionsMore"));
    connect(button, &QToolButton::clicked, this, &ToolOptions::moreRequested);
    layout_->addWidget(button, 0, Qt::AlignVCenter);
}

void ToolOptions::PaintIcons() {
    ink_ = QColor(Theme::Active().colors.text.primary);
    for (const Sibling& sibling : siblings_) {
        if (sibling.button) {
            sibling.button->setIcon(BrushIconFactory::GetIcon(sibling.tool, kToolIconPx));
        }
    }
}

void ToolOptions::SyncCombos() {
    for (const ComboMirror& combo : combos_) {
        if (combo.mirror) {
            CopyChoices(*combo.source, *combo.mirror);
        }
    }
}

} // namespace Draw::Zones
