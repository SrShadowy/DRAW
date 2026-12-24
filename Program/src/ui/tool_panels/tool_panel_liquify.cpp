#include "tool_panel_sections.hpp"
#include "tool_panel_widget.hpp"
#include "../theme/theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <cmath>

namespace Draw {

namespace {

// Os sliders da seção vão de 0 a 100 (%).
constexpr int kPercentMax = 100;
constexpr int kMinStrengthPercent = 1;

[[nodiscard]] int ToPercent(double fraction) noexcept {
    return static_cast<int>(std::lround(fraction * kPercentMax));
}

} // namespace

// F22 — Propriedades [Liquify]: o que o pincel faz com o desenho, a força, a dureza e os botões
// da sessão. O tamanho é o do pincel, na linha de tamanho de sempre.
ToolPanelSections::LiquifyControls ToolPanelSections::BuildLiquifyOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    const std::function<void()>& on_changed,
    const std::function<void(LiquifyTargets)>& on_targets,
    const std::function<void(LiquifyCommand)>& on_command) {
    const auto& panel_m = Theme::Active().metrics.panel;
    LiquifyControls controls;
    controls.container = new QWidget(owner);
    auto* layout = new QVBoxLayout(controls.container);
    layout->setContentsMargins(
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px,
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px);
    layout->setSpacing(panel_m.panel_spacing_px + 1);

    auto* title = new QLabel(UiText::tr("Propriedades [Liquify]"), controls.container);
    title->setStyleSheet(ThemeProject::ToolPanelTheme::MoveTitleStyle());
    layout->addWidget(title);

    auto* mode_row = new QHBoxLayout();
    mode_row->addWidget(new QLabel(UiText::tr("Modo:"), controls.container));
    controls.mode = new QComboBox(controls.container);
    controls.mode->addItem(UiText::tr("Empurrar"), static_cast<int>(LiquifyMode::Push));
    controls.mode->addItem(UiText::tr("Girar (horário)"), static_cast<int>(LiquifyMode::TwirlCW));
    controls.mode->addItem(UiText::tr("Girar (anti-horário)"), static_cast<int>(LiquifyMode::TwirlCCW));
    controls.mode->addItem(UiText::tr("Encolher"), static_cast<int>(LiquifyMode::Pinch));
    controls.mode->addItem(UiText::tr("Inflar"), static_cast<int>(LiquifyMode::Bloat));
    controls.mode->addItem(UiText::tr("Restaurar"), static_cast<int>(LiquifyMode::Restore));
    controls.mode->addItem(UiText::tr("Suavizar"), static_cast<int>(LiquifyMode::Smooth));
    controls.mode->setToolTip(UiText::tr("Empurrar arrasta o desenho. Girar, encolher e inflar seguem agindo com o\n"
                              "ponteiro parado. Restaurar devolve o original; suavizar tira ondulações."));
    mode_row->addWidget(controls.mode, 1);
    layout->addLayout(mode_row);
    QObject::connect(controls.mode, QOverload<int>::of(&QComboBox::currentIndexChanged), owner,
                     [on_changed](int) { on_changed(); });

    auto* targets_row = new QHBoxLayout();
    targets_row->addWidget(new QLabel(UiText::tr("Camadas:"), controls.container));
    controls.targets = new QComboBox(controls.container);
    controls.targets->addItem(UiText::tr("Selecionada / grupo"), static_cast<int>(LiquifyTargets::Selected));
    controls.targets->addItem(UiText::tr("Todas as visíveis"), static_cast<int>(LiquifyTargets::Visible));
    controls.targets->setToolTip(UiText::tr("Selecionada / grupo: a camada ativa, as marcadas no painel de camadas e o que\n"
                                 "está dentro de uma pasta ativa. Todas as visíveis: tudo o que aparece no\n"
                                 "canvas deforma junto, seja qual for a camada ativa.\n"
                                 "Camada bloqueada e Linework ficam sempre de fora."));
    targets_row->addWidget(controls.targets, 1);
    layout->addLayout(targets_row);
    QComboBox* const targets_combo = controls.targets;
    QObject::connect(targets_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), owner,
                     [targets_combo, on_targets](int) {
                         on_targets(static_cast<LiquifyTargets>(targets_combo->currentData().toInt()));
                     });

    const LiquifyBrush defaults;
    controls.strength = BuildSliderRow(
        controls.container, layout, UiText::tr("Força:"), kMinStrengthPercent, kPercentMax, ToPercent(defaults.strength),
        controls.strength_value, [on_changed](int) { on_changed(); });
    controls.hardness = BuildSliderRow(
        controls.container, layout, UiText::tr("Dureza:"), 0, kPercentMax, ToPercent(defaults.hardness),
        controls.hardness_value, [on_changed](int) { on_changed(); });
    controls.hardness->setToolTip(UiText::tr("0 = o efeito cai suave do centro até a borda; 100 = igual no círculo todo"));

    controls.pressure = new QCheckBox(UiText::tr("Pressão da caneta controla a força"), controls.container);
    controls.pressure->setChecked(defaults.pressure_strength);
    layout->addWidget(controls.pressure);
    QObject::connect(controls.pressure, &QCheckBox::toggled, owner, [on_changed](bool) { on_changed(); });

    auto* buttons = new QHBoxLayout();
    const auto add_button = [&](const QString& text, const QString& tip, LiquifyCommand command) {
        auto* button = new QPushButton(text, controls.container);
        button->setToolTip(tip);
        QObject::connect(button, &QPushButton::clicked, owner, [on_command, command]() { on_command(command); });
        buttons->addWidget(button);
        return button;
    };
    controls.apply = add_button(UiText::tr("Aplicar"), UiText::tr("Grava a deformação como um passo de desfazer [Enter]"),
                                LiquifyCommand::Apply);
    controls.cancel = add_button(UiText::tr("Cancelar"), UiText::tr("Devolve o desenho de antes [Esc]"), LiquifyCommand::Cancel);
    controls.restore = add_button(UiText::tr("Restaurar tudo"), UiText::tr("Zera a deformação e continua na ferramenta"),
                                  LiquifyCommand::RestoreAll);
    layout->addLayout(buttons);

    auto* description = new QLabel(
        UiText::tr("Arraste no canvas para deformar. Em \"Camadas\" escolha entre a camada ativa (com uma pasta "
        "ativa ou várias marcadas, todas juntas) e tudo o que está visível. O desenho é sempre "
        "recalculado do original, então passar várias vezes não borra. Enter (ou trocar de "
        "ferramenta) aplica, Esc cancela e Ctrl+Z volta o último gesto. Respeita a seleção e a "
        "transparência bloqueada.\n"
        "Em sala do Draw Coop cada gesto é aplicado ao soltar."),
        controls.container);
    description->setWordWrap(true);
    description->setStyleSheet(ThemeProject::ToolPanelTheme::MoveDescriptionStyle());
    layout->addWidget(description);

    parent_layout->addWidget(controls.container);
    controls.container->setVisible(false);
    return controls;
}

LiquifyBrush ToolPanelSections::LiquifyControls::Read() const {
    LiquifyBrush brush;
    brush.mode = static_cast<LiquifyMode>(mode->currentData().toInt());
    brush.strength = static_cast<double>(strength->value()) / kPercentMax;
    brush.hardness = static_cast<double>(hardness->value()) / kPercentMax;
    brush.pressure_strength = pressure->isChecked();
    return brush;
}

} // namespace Draw
