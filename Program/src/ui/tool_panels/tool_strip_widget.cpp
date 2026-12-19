#include "tool_strip_widget.hpp"
#include "../brush/brush_icon_factory.hpp"
#include "../brush/brush_preset_drag.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include <QVBoxLayout>

namespace Draw {

ToolStripWidget::ToolStripWidget(QWidget* parent)
    : QWidget(parent) {
    setFixedWidth(Theme::Active().metrics.panel.strip_width_px);
    setAcceptDrops(true);   // F34a: alvo do arraste de um preset da paleta
    SetupUI();
}

void ToolStripWidget::SetupUI() {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(
        panel_m.strip_margin_h_px,
        panel_m.strip_margin_v_px,
        panel_m.strip_margin_h_px,
        panel_m.strip_margin_v_px);
    layout->setSpacing(panel_m.strip_spacing_px);

    auto add_item = [this, layout, &panel_m](ToolCategory cat, ToolId def_id, const QString& tip) {
        auto* btn = new QToolButton(this);
        btn->setFixedSize(panel_m.strip_button_size_px, panel_m.strip_button_size_px);
        btn->setIconSize(QSize(panel_m.strip_icon_size_px, panel_m.strip_icon_size_px));
        btn->setIcon(BrushIconFactory::GetCategoryIcon(cat, panel_m.strip_icon_size_px));
        btn->setToolTip(tip);
        btn->setAutoRaise(true);

        connect(btn, &QToolButton::clicked, this, [this, cat, def_id]() {
            SetActiveCategory(cat);
            // A ferramenta vem antes do filtro: o painel escolhe o último item da categoria e só
            // depois o filtro confirma a categoria (SetCategoryFilter não pode resetar a escolha).
            emit toolSelected(def_id);
            emit categorySelected(cat);
        });

        layout->addWidget(btn);
        buttons_.push_back({cat, def_id, tip, btn});
    };

    add_item(ToolCategory::Navigation, ToolId::Hand, "Navegação / Pan [Espaço]");
    add_item(ToolCategory::Move, ToolId::Move, "Mover Camada [V]");
    add_item(ToolCategory::Selection, ToolId::SelectRect, "Seleção [M / W]");
    add_item(ToolCategory::Eyedropper, ToolId::Eyedropper, "Conta-gotas [I]");
    add_item(ToolCategory::Pen, ToolId::Pen, "Caneta / Tinta [P]");
    add_item(ToolCategory::Pencil, ToolId::Marker, "Lápis / Marcador");
    add_item(ToolCategory::Brush, ToolId::Brush, "Pincel / Pintura [B]");
    add_item(ToolCategory::Airbrush, ToolId::Airbrush, "Aerógrafo [A]");
    add_item(ToolCategory::Blend, ToolId::Smudge, "Mistura / Borrão [J]");
    add_item(ToolCategory::Eraser, ToolId::Eraser, "Borracha [E]");
    add_item(ToolCategory::Fill, ToolId::Bucket, "Balde / Preenchimento [G]");
    add_item(ToolCategory::Linework, ToolId::LineworkPen, "Linework (vetorial)");
    add_item(ToolCategory::Guide, ToolId::Ruler, "Régua / Guias de perspectiva");
    add_item(ToolCategory::Deform, ToolId::Liquify, "Liquify (deformar com o pincel)");

    layout->addStretch();
    UpdateButtonStyles();
    SetVectorMode(false);
}

void ToolStripWidget::SetVectorMode(bool vector_mode) {
    for (auto& item : buttons_) {
        if (!item.button) {
            continue;
        }
        const bool is_linework = (item.category == ToolCategory::Linework);
        const bool neutral = IsLayerNeutralTool(item.default_tool);
        item.button->setVisible(neutral || (vector_mode == is_linework));
    }
}

void ToolStripWidget::UpdateButtonStyles() {
    const QString active_style = ThemeProject::ToolPanelTheme::StripButtonStyle(true);
    const QString normal_style = ThemeProject::ToolPanelTheme::StripButtonStyle(false);

    for (auto& item : buttons_) {
        if (!item.button) {
            continue;
        }
        item.button->setStyleSheet((item.category == active_category_) ? active_style : normal_style);
    }
}

void ToolStripWidget::SetActiveCategory(ToolCategory cat) {
    if (active_category_ != cat) {
        active_category_ = cat;
        UpdateButtonStyles();
    }
}

void ToolStripWidget::SetActiveTool(ToolId id) {
    ToolCategory cat = GetToolCategory(id);
    SetActiveCategory(cat);
}

ToolCategory ToolStripWidget::CategoryAt(const QPoint& pos) const noexcept {
    for (const auto& item : buttons_) {
        if (item.button && item.button->isVisible() && item.button->geometry().contains(pos) &&
            IsPresetPlatformCategory(item.category)) {
            return item.category;
        }
    }
    return ToolCategory::All;
}

void ToolStripWidget::dragEnterEvent(QDragEnterEvent* event) {
    const QString id = BrushPresetIdFromMime(event->mimeData());
    if (id.isEmpty() || CategoryAt(event->position().toPoint()) == ToolCategory::All) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
}

void ToolStripWidget::dropEvent(QDropEvent* event) {
    const QString id = BrushPresetIdFromMime(event->mimeData());
    const ToolCategory cat = CategoryAt(event->position().toPoint());
    if (id.isEmpty() || cat == ToolCategory::All) {
        event->ignore();
        return;
    }
    emit presetDroppedOnCategory(id, cat);
    event->acceptProposedAction();
}

} // namespace Draw
