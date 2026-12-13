#include "tool_panel_sections.hpp"
#include "tool_panel_widget.hpp"
#include "../theme/theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace Draw {

// F41c/F41d — Propriedades [Régua]: o tipo da guia do traço. A geometria (régua, pontos de fuga)
// é desenhada no canvas com a ferramenta Régua. F41e: na mesma seção, a simetria do traço.
ToolPanelSections::GuideControls ToolPanelSections::BuildGuideOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    const std::function<void(GuideKind)>& on_changed,
    const std::function<void(SymmetryMode, int)>& on_symmetry_changed) {
    const auto& panel_m = Theme::Active().metrics.panel;
    GuideControls controls;
    controls.container = new QWidget(owner);
    auto* layout = new QVBoxLayout(controls.container);
    layout->setContentsMargins(
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px,
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px);
    layout->setSpacing(panel_m.panel_spacing_px + 1);

    auto* title = new QLabel("Propriedades [Régua]", controls.container);
    title->setStyleSheet(ThemeProject::ToolPanelTheme::MoveTitleStyle());
    layout->addWidget(title);

    auto* kind_row = new QHBoxLayout();
    kind_row->addWidget(new QLabel("Guia:", controls.container));
    controls.kind = new QComboBox(controls.container);
    controls.kind->addItem("Desligada", static_cast<int>(GuideKind::Off));
    controls.kind->addItem("Régua reta", static_cast<int>(GuideKind::Ruler));
    controls.kind->addItem("Perspectiva: 1 ponto", static_cast<int>(GuideKind::Perspective1));
    controls.kind->addItem("Perspectiva: 2 pontos", static_cast<int>(GuideKind::Perspective2));
    controls.kind->addItem("Perspectiva: 3 pontos", static_cast<int>(GuideKind::Perspective3));
    controls.kind->setToolTip("Com a guia ligada, os traços de pincel ficam presos a ela.\n"
                              "A guia é só da tela: não entra no documento nem no desfazer.");
    kind_row->addWidget(controls.kind, 1);
    layout->addLayout(kind_row);

    auto* description = new QLabel(
        "Régua reta: arraste no canvas para desenhá-la; os traços correm paralelos a ela. "
        "Shift prende o ângulo de 15 em 15 graus.\n"
        "Perspectiva: arraste os pontos de fuga; cada traço segue a linha mais próxima do seu "
        "movimento.",
        controls.container);
    description->setWordWrap(true);
    description->setStyleSheet(ThemeProject::ToolPanelTheme::MoveDescriptionStyle());
    layout->addWidget(description);

    QComboBox* combo = controls.kind;
    QObject::connect(combo, QOverload<int>::of(&QComboBox::activated), owner, [combo, on_changed](int) {
        on_changed(static_cast<GuideKind>(combo->currentData().toInt()));
    });

    auto* symmetry_row = new QHBoxLayout();
    symmetry_row->addWidget(new QLabel("Simetria:", controls.container));
    controls.symmetry = new QComboBox(controls.container);
    controls.symmetry->addItem("Desligada", static_cast<int>(SymmetryMode::Off));
    controls.symmetry->addItem("Espelho esquerda ↔ direita", static_cast<int>(SymmetryMode::LeftRight));
    controls.symmetry->addItem("Espelho cima ↔ baixo", static_cast<int>(SymmetryMode::TopBottom));
    controls.symmetry->addItem("Quatro cantos", static_cast<int>(SymmetryMode::Quadrants));
    controls.symmetry->addItem("Radial", static_cast<int>(SymmetryMode::Radial));
    controls.symmetry->setToolTip("Cada traço de pincel é repetido em volta do centro, num passo só de desfazer.\n"
                                  "Com a Régua, arraste o ponto do centro para mudá-lo de lugar.\n"
                                  "Em sala do Draw Coop a simetria não vale.");
    symmetry_row->addWidget(controls.symmetry, 1);
    layout->addLayout(symmetry_row);

    controls.radial_row = new QWidget(controls.container);
    auto* radial_layout = new QHBoxLayout(controls.radial_row);
    radial_layout->setContentsMargins(0, 0, 0, 0);
    radial_layout->addWidget(new QLabel("Traços:", controls.radial_row));
    controls.radial_count = new QSpinBox(controls.radial_row);
    controls.radial_count->setRange(kMinRadialCount, kMaxRadialCount);
    controls.radial_count->setValue(kDefaultRadialCount);
    radial_layout->addWidget(controls.radial_count, 1);
    layout->addWidget(controls.radial_row);
    controls.radial_row->setVisible(false);

    QComboBox* symmetry = controls.symmetry;
    QSpinBox* radial_count = controls.radial_count;
    QWidget* radial_row = controls.radial_row;
    const auto notify = [symmetry, radial_count, radial_row, on_symmetry_changed]() {
        const auto mode = static_cast<SymmetryMode>(symmetry->currentData().toInt());
        radial_row->setVisible(mode == SymmetryMode::Radial);
        on_symmetry_changed(mode, radial_count->value());
    };
    QObject::connect(symmetry, QOverload<int>::of(&QComboBox::activated), owner, [notify](int) { notify(); });
    QObject::connect(radial_count, QOverload<int>::of(&QSpinBox::valueChanged), owner, [notify](int) { notify(); });

    parent_layout->addWidget(controls.container);
    controls.container->setVisible(false);
    return controls;
}

void ToolPanelWidget::SetSymmetry(SymmetryMode mode, int radial_count) {
    if (!guide_controls_.symmetry) {
        return;
    }
    const QSignalBlocker combo_blocker(guide_controls_.symmetry);
    const QSignalBlocker spin_blocker(guide_controls_.radial_count);
    const int index = guide_controls_.symmetry->findData(static_cast<int>(mode));
    guide_controls_.symmetry->setCurrentIndex(index < 0 ? 0 : index);
    guide_controls_.radial_count->setValue(radial_count);
    guide_controls_.radial_row->setVisible(mode == SymmetryMode::Radial);
}

void ToolPanelWidget::SetGuideKind(GuideKind kind) {
    if (!guide_controls_.kind) {
        return;
    }
    const QSignalBlocker blocker(guide_controls_.kind);
    const int index = guide_controls_.kind->findData(static_cast<int>(kind));
    guide_controls_.kind->setCurrentIndex(index < 0 ? 0 : index);
}

} // namespace Draw
