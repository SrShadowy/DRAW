#include "tool_panel_widget.hpp"
#include "tool_panel_sections.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>

namespace Draw {

namespace {

constexpr char kWeightName[] = "lineworkWeight";
constexpr char kWeightValueName[] = "lineworkWeightValue";
constexpr char kEraserModeName[] = "lineworkEraserMode";
constexpr char kEraserSizeName[] = "lineworkEraserSize";
constexpr char kEraserSizeRowName[] = "lineworkEraserSizeRow";

void ShowSliderValue(QSlider* slider, QLineEdit* value) {
    QObject::connect(slider, &QSlider::valueChanged, value, [value](int v) { value->setText(QString::number(v)); });
}

void FillEraserModes(QComboBox* combo) {
    combo->addItem(UiText::tr("O traço inteiro"), static_cast<int>(LineworkEraserMode::WholeStroke));
    combo->addItem(UiText::tr("Entre dois nós"), static_cast<int>(LineworkEraserMode::Segment));
    combo->addItem(UiText::tr("Só onde passar"), static_cast<int>(LineworkEraserMode::UnderCursor));
}

} // namespace

QWidget* ToolPanelSections::BuildLineworkOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    int initial_weight_px,
    const std::function<void(int)>& on_weight_changed,
    const std::function<void(const LineworkEraserSettings&)>& on_eraser_changed) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* container = new QWidget(owner);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px,
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px);
    layout->setSpacing(panel_m.panel_spacing_px + 1);

    auto* lbl_title = new QLabel(UiText::tr("Propriedades [Linework]"), container);
    LiveTheme::Style(*lbl_title, []() { return ThemeProject::ToolPanelTheme::MoveTitleStyle(); });
    layout->addWidget(lbl_title);

    QLineEdit* weight_value = nullptr;
    QSlider* weight_slider = BuildSliderRow(
        container, layout, UiText::tr("Espessura (px):"), kLineworkWeightSliderMin, kLineworkWeightSliderMax,
        initial_weight_px, weight_value, on_weight_changed);
    weight_slider->setObjectName(kWeightName);
    weight_value->setObjectName(kWeightValueName);
    ShowSliderValue(weight_slider, weight_value);

    auto* eraser_row = new QHBoxLayout();
    eraser_row->addWidget(new QLabel(UiText::tr("Borracha apaga:"), container));
    auto* eraser_mode = new QComboBox(container);
    eraser_mode->setObjectName(kEraserModeName);
    FillEraserModes(eraser_mode);
    eraser_row->addWidget(eraser_mode, 1);
    layout->addLayout(eraser_row);

    auto* size_row = new QWidget(container);
    size_row->setObjectName(kEraserSizeRowName);
    auto* size_layout = new QVBoxLayout(size_row);
    size_layout->setContentsMargins(0, 0, 0, 0);
    QLineEdit* size_value = nullptr;
    QSlider* size_slider = BuildSliderRow(
        size_row, size_layout, UiText::tr("Tamanho da borracha (px):"), kLineworkMinEraserSizePx, kLineworkMaxEraserSizePx,
        kLineworkDefaultEraserSizePx, size_value, {});
    size_slider->setObjectName(kEraserSizeName);
    ShowSliderValue(size_slider, size_value);
    size_row->setVisible(false);
    layout->addWidget(size_row);

    const auto notify = [eraser_mode, size_slider, size_row, on_eraser_changed] {
        const auto mode = static_cast<LineworkEraserMode>(eraser_mode->currentData().toInt());
        size_row->setVisible(mode == LineworkEraserMode::UnderCursor);
        on_eraser_changed({mode, size_slider->value()});
    };
    QObject::connect(eraser_mode, QOverload<int>::of(&QComboBox::currentIndexChanged), owner, notify);
    QObject::connect(size_slider, &QSlider::valueChanged, owner, notify);

    auto* lbl_hint = new QLabel(
        UiText::tr("Pen: à mão livre · Curve/Line: clique para nós; na Curve, arraste antes de soltar para curvar; clique no "
        "primeiro nó fecha; duplo clique, dois toques da caneta ou Enter termina; Esc cancela · "
        "Edit: arraste o nó; arraste a linha para puxá-la (cria um nó ali); Shift+arrastar move o traço; "
        "o nó clicado mostra as alças de curva (Ctrl move uma só); duplo clique nele troca entre quina e curva; "
        "Ctrl+clique no nó o apaga, na linha corta o traço · Pressure: arraste o nó na horizontal · Eraser: Ctrl troca entre o traço inteiro e só onde passar"),
        container);
    lbl_hint->setWordWrap(true);
    LiveTheme::Style(*lbl_hint, []() { return ThemeProject::ToolPanelTheme::MoveDescriptionStyle(); });
    layout->addWidget(lbl_hint);

    container->setVisible(false);
    parent_layout->addWidget(container);
    return container;
}

ToolPanelSections::LineworkControls ToolPanelWidget::LineworkOptions() const {
    return {linework_controls_container_->findChild<QSlider*>(kWeightName),
            linework_controls_container_->findChild<QLineEdit*>(kWeightValueName),
            linework_controls_container_->findChild<QComboBox*>(kEraserModeName)};
}

void ToolPanelWidget::SetLineworkEraser(const LineworkEraserSettings& eraser) {
    auto* mode = linework_controls_container_->findChild<QComboBox*>(kEraserModeName);
    auto* size = linework_controls_container_->findChild<QSlider*>(kEraserSizeName);
    const QSignalBlocker quiet(this);   // os controles se acertam sozinhos, sem avisar que a pessoa mudou
    mode->setCurrentIndex(mode->findData(static_cast<int>(eraser.mode)));
    size->setValue(eraser.size_px);
}

} // namespace Draw
