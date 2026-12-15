#include "brush_param_form.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <bit>
#include <cmath>

namespace Draw {

namespace {

constexpr double kPercentScale = 100;
constexpr double kSmallRange = 20;     // faixa até isto: duas casas decimais
constexpr double kMediumRange = 1000;  // até isto: uma casa
constexpr int kSliderStretch = 1;

bool IsUnitRange(const BrushParamDesc& d) {
    return d.kind == BrushParamKind::Real && d.min >= 0 && d.max == 1;
}

int DecimalsFor(const BrushParamDesc& d) {
    if (d.kind != BrushParamKind::Real || IsUnitRange(d)) {
        return 0;
    }
    const double range = d.max - d.min;
    return range <= kSmallRange ? 2 : (range <= kMediumRange ? 1 : 0);
}

int SliderSteps(double value, int decimals) {
    return static_cast<int>(std::lround(value * std::pow(10, decimals)));
}

} // namespace

BrushParamForm::BrushParamForm(QWidget* parent) : QWidget(parent) {
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    // Um grupo por seção do catálogo, na ordem em que as seções aparecem.
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if ((desc.stores & kStorePresetJson) == 0) {
            continue;   // estabilizador: é da ferramenta, não do pincel salvo
        }
        QGroupBox* group = nullptr;
        for (QGroupBox* g : groups_) {
            if (g->property("group").toInt() == static_cast<int>(desc.group)) {
                group = g;
            }
        }
        if (!group) {
            group = new QGroupBox(QString::fromUtf8(BrushParamGroupLabel(desc.group).data(),
                                                    static_cast<int>(BrushParamGroupLabel(desc.group).size())), this);
            group->setProperty("group", static_cast<int>(desc.group));
            new QGridLayout(group);
            groups_.push_back(group);
            column->addWidget(group);
        }
        Row row;
        row.desc = &desc;
        row.group = group;
        rows_.push_back(row);
    }
    column->addStretch(1);
    for (Row& row : rows_) {
        auto* grid = static_cast<QGridLayout*>(row.group->layout());
        BuildRow(row, grid, grid->rowCount());
    }
    SetParams(BrushParams{});
}

void BrushParamForm::BuildRow(Row& row, QGridLayout* grid, int line) {
    const BrushParamDesc& d = *row.desc;
    const QString label = QString::fromUtf8(d.label.data(), static_cast<int>(d.label.size()));
    row.label = new QLabel(label + ":", row.group);
    grid->addWidget(row.label, line, 0);
    switch (d.kind) {
        case BrushParamKind::Toggle: {
            auto* check = new QCheckBox(row.group);
            connect(check, &QCheckBox::toggled, this, [this, &row](bool on) { Write(row, on ? 1 : 0); });
            row.control = check;
            break;
        }
        case BrushParamKind::Choice: {
            auto* combo = new QComboBox(row.group);
            for (int v = static_cast<int>(d.min); v <= static_cast<int>(d.max); ++v) {
                const size_t i = static_cast<size_t>(v - static_cast<int>(d.min));
                combo->addItem(i < d.choices.size()
                                   ? QString::fromUtf8(d.choices[i].data(), static_cast<int>(d.choices[i].size()))
                                   : QString::number(v),
                               v);
            }
            connect(combo, &QComboBox::activated, this,
                    [this, &row, combo](int index) { Write(row, combo->itemData(index).toInt()); });
            row.control = combo;
            break;
        }
        case BrushParamKind::Color: {
            // A cor é um valor do pincel (salvo no preset e enviada no coop), não a cor ativa.
            auto* button = new QPushButton(row.group);
            button->setToolTip("Escolha a cor do contorno do traço");
            connect(button, &QPushButton::clicked, this, [this, &row, button]() {
                const Color32 current = std::bit_cast<Color32>(
                    static_cast<uint32_t>(row.desc->get(params_)));
                const QColor chosen = QColorDialog::getColor(
                    QColor(current.r, current.g, current.b, current.a), this,
                    QString::fromUtf8(row.desc->label.data(), static_cast<int>(row.desc->label.size())),
                    QColorDialog::ShowAlphaChannel);
                if (chosen.isValid()) {
                    const Color32 picked(static_cast<uint8_t>(chosen.red()),
                                         static_cast<uint8_t>(chosen.green()),
                                         static_cast<uint8_t>(chosen.blue()),
                                         static_cast<uint8_t>(chosen.alpha()));
                    Write(row, static_cast<double>(std::bit_cast<uint32_t>(picked)));
                }
            });
            row.control = button;
            break;
        }
        case BrushParamKind::Real:
        case BrushParamKind::Integer: {
            row.scale = IsUnitRange(d) ? kPercentScale : 1;
            row.decimals = DecimalsFor(d);
            auto* spin = new QDoubleSpinBox(row.group);
            spin->setDecimals(row.decimals);
            spin->setRange(d.min * row.scale, d.max * row.scale);
            spin->setSuffix(IsUnitRange(d) ? " %" : "");
            spin->setKeyboardTracking(false);
            auto* slider = new QSlider(Qt::Horizontal, row.group);
            slider->setRange(SliderSteps(d.min * row.scale, row.decimals), SliderSteps(d.max * row.scale, row.decimals));
            connect(slider, &QSlider::valueChanged, spin, [spin, &row](int steps) {
                spin->setValue(steps / std::pow(10, row.decimals));
            });
            connect(spin, &QDoubleSpinBox::valueChanged, this, [this, &row, slider](double shown) {
                const QSignalBlocker block(slider);
                slider->setValue(SliderSteps(shown, row.decimals));
                Write(row, shown / row.scale);
            });
            row.slider = slider;
            row.control = spin;
            grid->addWidget(slider, line, 1);
            grid->setColumnStretch(1, kSliderStretch);
            break;
        }
    }
    grid->addWidget(row.control, line, row.slider ? 2 : 1, 1, row.slider ? 1 : 2);
}

void BrushParamForm::SetParams(const BrushParams& params) {
    params_ = params;
    for (const Row& row : rows_) {
        ShowValue(row);
    }
    RefreshVisibility();
}

void BrushParamForm::ShowValue(const Row& row) {
    const double value = row.desc->get(params_);
    const QSignalBlocker block_control(row.control);
    if (auto* check = qobject_cast<QCheckBox*>(row.control)) {
        check->setChecked(value != 0);
    } else if (auto* combo = qobject_cast<QComboBox*>(row.control)) {
        combo->setCurrentIndex(combo->findData(static_cast<int>(value)));
    } else if (auto* spin = qobject_cast<QDoubleSpinBox*>(row.control)) {
        const QSignalBlocker block_slider(row.slider);
        spin->setValue(value * row.scale);
        static_cast<QSlider*>(row.slider)->setValue(SliderSteps(value * row.scale, row.decimals));
    } else if (auto* button = qobject_cast<QPushButton*>(row.control)) {
        const Color32 c = std::bit_cast<Color32>(static_cast<uint32_t>(value));
        button->setText(QString("#%1%2%3").arg(c.r, 2, 16, QLatin1Char('0'))
                            .arg(c.g, 2, 16, QLatin1Char('0'))
                            .arg(c.b, 2, 16, QLatin1Char('0')));
        button->setStyleSheet(QString("background-color: rgb(%1,%2,%3);").arg(c.r).arg(c.g).arg(c.b));
    }
}

void BrushParamForm::Write(const Row& row, double value) {
    row.desc->set(params_, row.desc->Clamp(value));
    if (row.desc->pid == BrushParamId::Mode) {
        RefreshVisibility();
    }
    emit paramsChanged(params_);
}

void BrushParamForm::SetFilter(const QString& text) {
    filter_ = text.trimmed();
    RefreshVisibility();
}

void BrushParamForm::RefreshVisibility() {
    for (const Row& row : rows_) {
        const bool applies = row.desc->AppliesTo(params_.mode);
        const bool matches = filter_.isEmpty() || row.label->text().contains(filter_, Qt::CaseInsensitive);
        const bool visible = applies && matches;
        row.label->setVisible(visible);
        row.control->setVisible(visible);
        if (row.slider) {
            row.slider->setVisible(visible);
        }
    }
    for (QGroupBox* group : groups_) {
        bool any = false;
        for (const Row& row : rows_) {
            any = any || (row.group == group && !row.label->isHidden());
        }
        group->setVisible(any);
    }
}

QWidget* BrushParamForm::ControlFor(BrushParamId pid) const {
    for (const Row& row : rows_) {
        if (row.desc->pid == pid) {
            return row.control;
        }
    }
    return nullptr;
}

bool BrushParamForm::IsRowVisible(BrushParamId pid) const {
    for (const Row& row : rows_) {
        if (row.desc->pid == pid) {
            return !row.label->isHidden();
        }
    }
    return false;
}

} // namespace Draw
