#include "tool_panel_sections.hpp"
#include "tool_panel_widget.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <cmath>

namespace Draw {

namespace {

constexpr double kHalfTurnDeg = 180.0;

} // namespace

// F41c/F41d — Propriedades [Régua]: o tipo da guia do traço. A geometria (régua, pontos de fuga)
// é desenhada no canvas com a ferramenta Régua. F41e: na mesma seção, a simetria do traço.
ToolPanelSections::GuideControls ToolPanelSections::BuildGuideOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    const std::function<void(GuideKind)>& on_changed,
    const std::function<void(bool all)>& on_remove_rulers,
    const std::function<void(const SymmetrySettings&)>& on_symmetry_changed,
    const std::function<void(bool add)>& on_loose_line) {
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

    auto* title = new QLabel(UiText::tr("Propriedades [Régua]"), controls.container);
    LiveTheme::Style(*title, []() { return ThemeProject::ToolPanelTheme::MoveTitleStyle(); });
    layout->addWidget(title);

    auto* kind_row = new QHBoxLayout();
    kind_row->addWidget(new QLabel(UiText::tr("Guia:"), controls.container));
    controls.kind = new QComboBox(controls.container);
    controls.kind->addItem(UiText::tr("Desligada"), static_cast<int>(GuideKind::Off));
    controls.kind->addItem(UiText::tr("Régua reta (traços paralelos)"), static_cast<int>(GuideKind::Ruler));
    controls.kind->addItem(UiText::tr("Régua livre (traço sobre ela)"), static_cast<int>(GuideKind::RulerOnLine));
    controls.kind->addItem(UiText::tr("Elipse (traço sobre ela)"), static_cast<int>(GuideKind::Ellipse));
    controls.kind->addItem(UiText::tr("Curva (traço sobre ela)"), static_cast<int>(GuideKind::Curve));
    controls.kind->addItem(UiText::tr("Perspectiva: 1 ponto"), static_cast<int>(GuideKind::Perspective1));
    controls.kind->addItem(UiText::tr("Perspectiva: 2 pontos"), static_cast<int>(GuideKind::Perspective2));
    controls.kind->addItem(UiText::tr("Perspectiva: 3 pontos"), static_cast<int>(GuideKind::Perspective3));
    controls.kind->setToolTip(UiText::tr("Com a guia ligada, os traços de pincel ficam presos a ela.\n"
                              "A guia é só da tela: não entra no documento nem no desfazer."));
    kind_row->addWidget(controls.kind, 1);
    layout->addLayout(kind_row);

    auto* remove_row = new QHBoxLayout();
    controls.remove_ruler = new QPushButton(UiText::tr("Excluir Régua"), controls.container);
    controls.remove_ruler->setToolTip(UiText::tr("Tira a régua escolhida, a que aparece mais forte no desenho."));
    controls.remove_all_rulers = new QPushButton(UiText::tr("Excluir Todas"), controls.container);
    controls.remove_all_rulers->setToolTip(UiText::tr("Tira todas as réguas do desenho."));
    remove_row->addWidget(controls.remove_ruler);
    remove_row->addWidget(controls.remove_all_rulers);
    layout->addLayout(remove_row);
    QObject::connect(controls.remove_ruler, &QPushButton::clicked, owner, [on_remove_rulers]() { on_remove_rulers(false); });
    QObject::connect(controls.remove_all_rulers, &QPushButton::clicked, owner,
                     [on_remove_rulers]() { on_remove_rulers(true); });

    auto* description = new QLabel(
        UiText::tr("Régua: arraste no canvas para desenhá-la. As pontas giram, o corpo move a régua inteira "
        "e Shift prende o ângulo de 15 em 15 graus. Na régua reta os traços correm paralelos a ela; "
        "na régua livre, em cima dela.\n"
        "Cada arraste no vazio cria mais uma régua, e cada traço segue a mais próxima de onde começa.\n"
        "Elipse: arraste de canto a canto (Shift faz um círculo). As alças do contorno esticam e giram; "
        "o meio e o contorno movem.\n"
        "Curva: arraste de ponta a ponta e puxe os pontos para entortá-la. Clicar na linha cria um "
        "ponto; clicar num ponto de dentro tira.\n"
        "Perspectiva: arraste os pontos de fuga; cada traço segue a linha mais próxima do seu "
        "movimento."),
        controls.container);
    description->setWordWrap(true);
    LiveTheme::Style(*description, []() { return ThemeProject::ToolPanelTheme::MoveDescriptionStyle(); });
    layout->addWidget(description);

    QComboBox* combo = controls.kind;
    QObject::connect(combo, QOverload<int>::of(&QComboBox::activated), owner, [combo, on_changed](int) {
        on_changed(static_cast<GuideKind>(combo->currentData().toInt()));
    });

    auto* symmetry_row = new QHBoxLayout();
    symmetry_row->addWidget(new QLabel(UiText::tr("Simetria:"), controls.container));
    controls.symmetry = new QComboBox(controls.container);
    controls.symmetry->addItem(UiText::tr("Desligada"), static_cast<int>(SymmetryMode::Off));
    controls.symmetry->addItem(UiText::tr("Espelho esquerda ↔ direita"), static_cast<int>(SymmetryMode::LeftRight));
    controls.symmetry->addItem(UiText::tr("Espelho cima ↔ baixo"), static_cast<int>(SymmetryMode::TopBottom));
    controls.symmetry->addItem(UiText::tr("Quatro cantos"), static_cast<int>(SymmetryMode::Quadrants));
    controls.symmetry->addItem(UiText::tr("Radial"), static_cast<int>(SymmetryMode::Radial));
    controls.symmetry->addItem(UiText::tr("Espelho livre"), static_cast<int>(SymmetryMode::FreeLines));
    controls.symmetry->addItem(UiText::tr("Linhas soltas"), static_cast<int>(SymmetryMode::LooseLines));
    controls.symmetry->setToolTip(UiText::tr("Cada traço de pincel é repetido em volta do centro, num passo só de desfazer.\n"
                                  "Com a Régua, arraste o ponto do centro para mudá-lo de lugar. No espelho\n"
                                  "livre, arraste o anel para girar as linhas (Shift: de 15 em 15 graus).\n"
                                  "Nas linhas soltas, cada uma tem seu lugar e ângulo e copia só o traço original;\n"
                                  "com a guia desligada, arrastar no vazio desenha mais uma."));
    symmetry_row->addWidget(controls.symmetry, 1);
    layout->addLayout(symmetry_row);

    controls.radial_row = new QWidget(controls.container);
    auto* radial_layout = new QHBoxLayout(controls.radial_row);
    radial_layout->setContentsMargins(0, 0, 0, 0);
    radial_layout->addWidget(new QLabel(UiText::tr("Traços:"), controls.radial_row));
    controls.radial_count = new QSpinBox(controls.radial_row);
    controls.radial_count->setRange(kMinRadialCount, kMaxRadialCount);
    controls.radial_count->setValue(kDefaultRadialCount);
    radial_layout->addWidget(controls.radial_count, 1);
    layout->addWidget(controls.radial_row);
    controls.radial_row->setVisible(false);

    controls.free_row = new QWidget(controls.container);
    auto* free_layout = new QHBoxLayout(controls.free_row);
    free_layout->setContentsMargins(0, 0, 0, 0);
    free_layout->addWidget(new QLabel(UiText::tr("Linhas:"), controls.free_row));
    controls.line_count = new QSpinBox(controls.free_row);
    controls.line_count->setRange(kMinFreeLineCount, kMaxFreeLineCount);
    free_layout->addWidget(controls.line_count, 1);
    free_layout->addWidget(new QLabel(UiText::tr("Ângulo:"), controls.free_row));
    controls.axis_angle = new QDoubleSpinBox(controls.free_row);
    controls.axis_angle->setRange(0, kHalfTurnDeg);
    controls.axis_angle->setDecimals(1);
    controls.axis_angle->setSuffix("°");
    controls.axis_angle->setWrapping(true);
    free_layout->addWidget(controls.axis_angle, 1);
    layout->addWidget(controls.free_row);

    controls.loose_row = new QWidget(controls.container);
    auto* loose_layout = new QHBoxLayout(controls.loose_row);
    loose_layout->setContentsMargins(0, 0, 0, 0);
    controls.add_line = new QPushButton(UiText::tr("Nova Linha"), controls.loose_row);
    controls.add_line->setToolTip(UiText::tr("Cria mais uma linha de espelho, em pé, perto do meio da folha."));
    controls.remove_line = new QPushButton(UiText::tr("Excluir Linha"), controls.loose_row);
    controls.remove_line->setToolTip(UiText::tr("Tira a linha escolhida, a da alça cheia. Sem linhas, a simetria desliga."));
    loose_layout->addWidget(controls.add_line);
    loose_layout->addWidget(controls.remove_line);
    layout->addWidget(controls.loose_row);
    QObject::connect(controls.add_line, &QPushButton::clicked, owner, [on_loose_line]() { on_loose_line(true); });
    QObject::connect(controls.remove_line, &QPushButton::clicked, owner, [on_loose_line]() { on_loose_line(false); });
    controls.SyncSymmetry(SymmetrySettings{});

    const GuideControls shown = controls;
    const auto notify = [shown, on_symmetry_changed]() {
        const SymmetrySettings settings = shown.ReadSymmetry();
        shown.radial_row->setVisible(settings.mode == SymmetryMode::Radial);
        shown.free_row->setVisible(settings.mode == SymmetryMode::FreeLines);
        shown.loose_row->setVisible(settings.mode == SymmetryMode::LooseLines);
        on_symmetry_changed(settings);
    };
    QObject::connect(controls.symmetry, QOverload<int>::of(&QComboBox::activated), owner, [notify](int) { notify(); });
    QObject::connect(controls.radial_count, QOverload<int>::of(&QSpinBox::valueChanged), owner,
                     [notify](int) { notify(); });
    QObject::connect(controls.line_count, QOverload<int>::of(&QSpinBox::valueChanged), owner,
                     [notify](int) { notify(); });
    QObject::connect(controls.axis_angle, QOverload<double>::of(&QDoubleSpinBox::valueChanged), owner,
                     [notify](double) { notify(); });

    parent_layout->addWidget(controls.container);
    controls.container->setVisible(false);
    return controls;
}

SymmetrySettings ToolPanelSections::GuideControls::ReadSymmetry() const {
    SymmetrySettings settings;
    settings.mode = static_cast<SymmetryMode>(symmetry->currentData().toInt());
    settings.radial_count = radial_count->value();
    settings.line_count = line_count->value();
    settings.axis_angle_rad = DegToRad(axis_angle->value());
    return settings;
}

void ToolPanelSections::GuideControls::SyncSymmetry(const SymmetrySettings& settings) const {
    const QSignalBlocker combo_blocker(symmetry);
    const QSignalBlocker radial_blocker(radial_count);
    const QSignalBlocker line_blocker(line_count);
    const QSignalBlocker angle_blocker(axis_angle);
    const int index = symmetry->findData(static_cast<int>(settings.mode));
    symmetry->setCurrentIndex(index < 0 ? 0 : index);
    radial_count->setValue(settings.radial_count);
    line_count->setValue(settings.line_count);
    // Uma linha a 200° é a mesma a 20°: o painel mostra de 0 a 180.
    double degrees = std::fmod(RadToDeg(settings.axis_angle_rad), kHalfTurnDeg);
    if (degrees < 0) {
        degrees += kHalfTurnDeg;
    }
    axis_angle->setValue(degrees);
    radial_row->setVisible(settings.mode == SymmetryMode::Radial);
    free_row->setVisible(settings.mode == SymmetryMode::FreeLines);
    loose_row->setVisible(settings.mode == SymmetryMode::LooseLines);
}

void ToolPanelWidget::SetGuideKind(GuideKind kind) {
    if (!guide_controls_.kind) {
        return;
    }
    const QSignalBlocker blocker(guide_controls_.kind);
    const int index = guide_controls_.kind->findData(static_cast<int>(kind));
    guide_controls_.kind->setCurrentIndex(index < 0 ? 0 : index);
    emit toolOptionsSynced();
}

void ToolPanelWidget::SetSymmetry(const SymmetrySettings& settings) {
    if (guide_controls_.symmetry) {
        guide_controls_.SyncSymmetry(settings);
        emit toolOptionsSynced();
    }
}

} // namespace Draw
