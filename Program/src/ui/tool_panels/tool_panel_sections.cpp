#include "tool_panel_sections.hpp"
#include "slider_value_edit.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include <QCheckBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QRadioButton>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace Draw {

namespace {

// O QAbstractSlider consome a roda SEMPRE, com ou sem foco (qabstractslider.cpp do Qt).
// No painel, os sliders vivem dentro de um QScrollArea: rolar o painel com o cursor por cima
// de um slider mexia no pincel em silencio (bug da Caneta G com densidade 0). Sem foco, o
// slider agora ignora a roda; o evento sobe para o QScrollArea, que rola o painel como antes.
// Com foco (depois de clicar no slider), a roda continua ajustando o valor.
class SliderWheelGuard : public QObject {
public:
    explicit SliderWheelGuard(QSlider* slider) : QObject(slider) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Wheel) {
            auto* slider = qobject_cast<QSlider*>(watched);
            if (slider && !slider->hasFocus()) {
                event->ignore();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

// Número digitado na caixa de uma linha comum: vira o valor do slider, arredondado e dentro da
// faixa.
bool ApplyTypedSliderValue(QSlider* slider, const QString& text) {
    double typed = 0;
    if (!SliderValueEdit::ParseNumber(text, typed)) {
        return false;
    }
    const double clamped = std::clamp(typed, static_cast<double>(slider->minimum()),
                                      static_cast<double>(slider->maximum()));
    slider->setValue(static_cast<int>(std::lround(clamped)));
    return true;
}

} // namespace

QComboBox* ToolPanelSections::BuildStabilizerRow(
    QWidget* owner,
    QBoxLayout* parent_layout,
    int default_index,
    const std::function<void(int)>& on_changed) {
    auto* stab_box = new QHBoxLayout();
    auto* lbl_stab = new QLabel(UiText::tr("Estabilizador:"), owner);
    lbl_stab->setStyleSheet(ThemeProject::ToolPanelTheme::StabilizerLabelStyle());
    stab_box->addWidget(lbl_stab);

    auto* combo = new QComboBox(owner);
    combo->addItem(UiText::tr("0 (Desligado)"), 0);
    for (int i = 1; i <= 15; ++i) {
        combo->addItem(QString::number(i), i);
    }
    for (int s = 1; s <= 7; ++s) {
        combo->addItem(UiText::tr("S-%1 (Super)").arg(s), 15 + s);
    }
    combo->setCurrentIndex(default_index);
    QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                     owner, [on_changed](int idx) {
                         if (on_changed) {
                             on_changed(idx);
                         }
                     });
    stab_box->addWidget(combo);
    parent_layout->addLayout(stab_box);
    return combo;
}

QSlider* ToolPanelSections::BuildSliderRow(
    QWidget* owner,
    QBoxLayout* parent_layout,
    const QString& title,
    int min_v,
    int max_v,
    int cur_v,
    QLineEdit*& val_label,
    const std::function<void(int)>& on_changed,
    QWidget** container_out,
    std::function<bool(const QString&)> on_typed) {
    // F21c: a linha inteira vive num QWidget para poder ser escondida por pincel (F21c).
    auto* container = new QWidget(owner);
    auto* v_box = new QVBoxLayout(container);
    v_box->setContentsMargins(0, 0, 0, 0);
    v_box->setSpacing(1);

    auto* slider = new QSlider(Qt::Horizontal, owner);
    slider->setRange(min_v, max_v);
    slider->setValue(cur_v);

    const bool default_typing = !on_typed;
    auto* value_edit = new SliderValueEdit(owner, std::move(on_typed));
    value_edit->setText(QString::number(cur_v));
    if (default_typing) {
        value_edit->SetCommit([slider, value_edit](const QString& text) {
            if (!ApplyTypedSliderValue(slider, text)) {
                return false;
            }
            // Digitar o valor que já estava (ou "020") não move o slider: a caixa volta ao número limpo.
            value_edit->setText(QString::number(slider->value()));
            return true;
        });
    }
    val_label = value_edit;

    auto* row_l = new QHBoxLayout();
    row_l->addWidget(new QLabel(title, owner));
    row_l->addWidget(val_label);
    slider->installEventFilter(new SliderWheelGuard(slider));
    QObject::connect(slider, &QSlider::valueChanged, owner, [on_changed](int v) {
        if (on_changed) {
            on_changed(v);
        }
    });

    v_box->addLayout(row_l);
    v_box->addWidget(slider);
    parent_layout->addWidget(container);
    if (container_out) {
        *container_out = container;
    }
    return slider;
}

void ToolPanelSections::BuildSizePresets(
    QWidget* owner,
    QBoxLayout* parent_layout,
    const std::function<void(double)>& on_size_clicked) {
    const auto& panel_m = Theme::Active().metrics.panel;
    const QString btn_style = ThemeProject::ToolPanelTheme::SizePresetButtonStyle();

    const std::vector<double> presets = {
        1.0, 2.0, 3.0, 5.0, 8.0,
        12.0, 20.0, 35.0, 50.0, 80.0,
        150.0, 300.0, 600.0, 1500.0, 5000.0
    };
    auto* preset_grid = new QGridLayout();
    preset_grid->setSpacing(panel_m.size_preset_spacing_px);

    int row = 0;
    int col = 0;
    for (double s : presets) {
        QString s_txt = (s >= 1000.0) ? QString("%1k").arg(static_cast<int>(s / 1000)) : QString::number(s);
        if (s == 1500.0) {
            s_txt = "1.5k";
        }
        auto* btn = new QPushButton(s_txt, owner);
        btn->setFixedHeight(panel_m.size_preset_height_px);
        btn->setStyleSheet(btn_style);
        QObject::connect(btn, &QPushButton::clicked, owner, [on_size_clicked, s]() {
            if (on_size_clicked) {
                on_size_clicked(s);
            }
        });
        preset_grid->addWidget(btn, row, col);

        ++col;
        if (col >= 5) {
            col = 0;
            ++row;
        }
    }
    parent_layout->addLayout(preset_grid);
}

QWidget* ToolPanelSections::BuildMoveOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    const std::function<void(int, int)>& on_nudge) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* move_container = new QWidget(owner);
    auto* move_l = new QVBoxLayout(move_container);
    move_l->setContentsMargins(
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px,
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px);
    move_l->setSpacing(panel_m.panel_spacing_px + 2);

    auto* lbl_title = new QLabel(UiText::tr("Propriedades [Mover]"), move_container);
    lbl_title->setStyleSheet(ThemeProject::ToolPanelTheme::MoveTitleStyle());
    move_l->addWidget(lbl_title);

    auto* lbl_desc = new QLabel(
        UiText::tr("Arraste no canvas para mover a camada ativa livremente.\nUse Ctrl+Z para desfazer."),
        move_container);
    lbl_desc->setWordWrap(true);
    lbl_desc->setStyleSheet(ThemeProject::ToolPanelTheme::MoveDescriptionStyle());
    move_l->addWidget(lbl_desc);

    auto* lbl_nudge = new QLabel(UiText::tr("Ajuste Fino (Nudge 1px):"), move_container);
    lbl_nudge->setStyleSheet(ThemeProject::ToolPanelTheme::NudgeHeadingStyle());
    move_l->addWidget(lbl_nudge);

    auto* grid_nudge = new QGridLayout();
    grid_nudge->setSpacing(panel_m.strip_margin_h_px);

    const QString nudge_style = ThemeProject::ToolPanelTheme::NudgeButtonStyle();
    auto make_nudge_btn = [owner, on_nudge, &panel_m, &nudge_style](Qt::ArrowType direction, int dx, int dy) -> QPushButton* {
        auto* btn = new QPushButton(owner);
        btn->setIcon(UiIcons::Triangle(direction));
        btn->setFixedSize(panel_m.nudge_btn_w_px, panel_m.nudge_btn_h_px);
        btn->setStyleSheet(nudge_style);
        QObject::connect(btn, &QPushButton::clicked, owner, [on_nudge, dx, dy]() {
            if (on_nudge) {
                on_nudge(dx, dy);
            }
        });
        return btn;
    };

    grid_nudge->addWidget(make_nudge_btn(Qt::UpArrow, 0, -1), 0, 1);
    grid_nudge->addWidget(make_nudge_btn(Qt::LeftArrow, -1, 0), 1, 0);
    grid_nudge->addWidget(make_nudge_btn(Qt::DownArrow, 0, 1), 1, 1);
    grid_nudge->addWidget(make_nudge_btn(Qt::RightArrow, 1, 0), 1, 2);

    auto* nudge_w = new QWidget(move_container);
    nudge_w->setLayout(grid_nudge);
    move_l->addWidget(nudge_w, 0, Qt::AlignCenter);

    move_l->addStretch();
    move_container->setVisible(false);
    parent_layout->addWidget(move_container);
    return move_container;
}

QWidget* ToolPanelSections::BuildLineworkOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    int initial_weight_px,
    const std::function<void(int)>& on_weight_changed,
    const std::function<void(bool)>& on_erase_segment_changed) {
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
    lbl_title->setStyleSheet(ThemeProject::ToolPanelTheme::MoveTitleStyle());
    layout->addWidget(lbl_title);

    QLineEdit* weight_value = nullptr;
    QSlider* weight_slider = BuildSliderRow(
        container, layout, UiText::tr("Espessura (px):"), kLineworkWeightSliderMin, kLineworkWeightSliderMax,
        initial_weight_px, weight_value, on_weight_changed);
    QObject::connect(weight_slider, &QSlider::valueChanged, weight_value, [weight_value](int v) {
        weight_value->setText(QString::number(v));
    });

    auto* erase_segment = new QCheckBox(UiText::tr("Borracha: só o trecho entre dois nós"), container);
    erase_segment->setObjectName("lineworkEraseSegment");
    erase_segment->setToolTip(UiText::tr("Desligado, a borracha apaga o traço inteiro."));
    layout->addWidget(erase_segment);
    QObject::connect(erase_segment, &QCheckBox::toggled, owner, on_erase_segment_changed);

    auto* lbl_hint = new QLabel(
        UiText::tr("Pen: à mão livre · Curve/Line: clique para nós, Enter ou duplo clique termina, Esc cancela · "
        "Edit: arraste o nó (Ctrl+clique apaga) · Pressure: arraste o nó na horizontal"),
        container);
    lbl_hint->setWordWrap(true);
    lbl_hint->setStyleSheet(ThemeProject::ToolPanelTheme::MoveDescriptionStyle());
    layout->addWidget(lbl_hint);

    container->setVisible(false);
    parent_layout->addWidget(container);
    return container;
}

QWidget* ToolPanelSections::BuildSelectionOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    bool initial_filled,
    const std::function<void(bool)>& on_fill_changed,
    const std::function<void(bool)>& on_morph) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* container = new QWidget(owner);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px,
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px);
    layout->setSpacing(panel_m.panel_spacing_px + 1);

    auto* lbl_title = new QLabel(UiText::tr("Propriedades [Seleção]"), container);
    lbl_title->setStyleSheet(ThemeProject::ToolPanelTheme::MoveTitleStyle());
    layout->addWidget(lbl_title);

    auto* lbl_display = new QLabel(UiText::tr("Exibição da seleção:"), container);
    lbl_display->setStyleSheet(ThemeProject::ToolPanelTheme::NudgeHeadingStyle());
    layout->addWidget(lbl_display);

    auto* radio_outline = new QRadioButton(UiText::tr("Transparente (só contorno)"), container);
    auto* radio_filled = new QRadioButton(UiText::tr("Colorida"), container);
    radio_outline->setChecked(!initial_filled);
    radio_filled->setChecked(initial_filled);
    layout->addWidget(radio_outline);
    layout->addWidget(radio_filled);

    QObject::connect(radio_filled, &QRadioButton::toggled, owner, [on_fill_changed](bool checked) {
        if (on_fill_changed) {
            on_fill_changed(checked);
        }
    });

    auto* lbl_border = new QLabel(UiText::tr("Borda da seleção:"), container);
    lbl_border->setStyleSheet(ThemeProject::ToolPanelTheme::NudgeHeadingStyle());
    layout->addWidget(lbl_border);

    auto* morph_row = new QHBoxLayout();
    auto* btn_expand = new QPushButton(UiText::tr("Expandir…"), container);
    auto* btn_contract = new QPushButton(UiText::tr("Encolher…"), container);
    btn_expand->setToolTip(UiText::tr("Cresce a borda em N pixels; pode arredondar o canto."));
    btn_contract->setToolTip(UiText::tr("Encolhe a borda em N pixels; pode arredondar o canto."));
    morph_row->addWidget(btn_expand);
    morph_row->addWidget(btn_contract);
    layout->addLayout(morph_row);
    QObject::connect(btn_expand, &QPushButton::clicked, owner, [on_morph]() {
        if (on_morph) {
            on_morph(true);
        }
    });
    QObject::connect(btn_contract, &QPushButton::clicked, owner, [on_morph]() {
        if (on_morph) {
            on_morph(false);
        }
    });

    auto* lbl_hint = new QLabel(
        UiText::tr("Shift: adicionar · Ctrl: subtrair\n"
        "A varinha detecta por padrão nas camadas visíveis; mude em Propriedades [Varinha]."),
        container);
    lbl_hint->setWordWrap(true);
    lbl_hint->setStyleSheet(ThemeProject::ToolPanelTheme::MoveDescriptionStyle());
    layout->addWidget(lbl_hint);

    container->setVisible(false);
    parent_layout->addWidget(container);
    return container;
}

} // namespace Draw
