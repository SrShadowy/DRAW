#include "pressure_preferences_page.hpp"
#include "pressure_test_pad.hpp"
#include "../brush/brush_curve_editor.hpp"
#include "../common/ui_text.hpp"
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <cmath>

namespace Draw {

namespace {

constexpr int kPercent = 100;

int ToPercent(double value) {
    return static_cast<int>(std::lround(value * kPercent));
}

} // namespace

PressurePreferencesPage::PressurePreferencesPage(const std::vector<CurvePoint>& current, QWidget* parent)
    : QWidget(parent), edited_(IsValidPressureCurve(current) ? current : DefaultPressureCurve()) {
    auto* layout = new QVBoxLayout(this);

    auto* curve_box = new QGroupBox(UiText::tr("Curva de pressão da caneta"), this);
    auto* curve_layout = new QVBoxLayout(curve_box);
    auto* note = new QLabel(
        UiText::tr("Vale para todos os pincéis e para qualquer mesa. Na horizontal, a força que você faz; na "
        "vertical, a pressão que o pincel recebe. Arraste os pontos, clique para criar um e use o "
        "botão direito para apagar. Os sensores de cada pincel continuam valendo por cima desta curva."),
        curve_box);
    note->setWordWrap(true);
    curve_layout->addWidget(note);

    editor_ = new BrushCurveEditor(curve_box);
    curve_layout->addWidget(editor_, 0, Qt::AlignHCenter);

    auto* presets = new QHBoxLayout();
    linear_button_ = new QPushButton(UiText::tr("Linear (padrão)"), curve_box);
    soft_button_ = new QPushButton(UiText::tr("Suave"), curve_box);
    firm_button_ = new QPushButton(UiText::tr("Firme"), curve_box);
    soft_button_->setToolTip(UiText::tr("Pouca força já dá o traço cheio."));
    firm_button_->setToolTip(UiText::tr("É preciso apertar mais para o traço engrossar."));
    presets->addWidget(linear_button_);
    presets->addWidget(soft_button_);
    presets->addWidget(firm_button_);
    presets->addStretch(1);
    curve_layout->addLayout(presets);
    layout->addWidget(curve_box);

    auto* test_box = new QGroupBox(UiText::tr("Testar"), this);
    auto* test_layout = new QVBoxLayout(test_box);
    pad_ = new PressureTestPad(test_box);
    test_layout->addWidget(pad_);
    auto* test_footer = new QHBoxLayout();
    readout_ = new QLabel(UiText::tr("Risque com a caneta para ver a pressão."), test_box);
    auto* clear = new QPushButton(UiText::tr("Limpar"), test_box);
    test_footer->addWidget(readout_, 1);
    test_footer->addWidget(clear);
    test_layout->addLayout(test_footer);
    layout->addWidget(test_box);
    layout->addStretch(1);

    connect(editor_, &BrushCurveEditor::curveChanged, this, &PressurePreferencesPage::SetCurve);
    connect(linear_button_, &QPushButton::clicked, this, [this]() { ApplyPreset(PressurePreset::Linear); });
    connect(soft_button_, &QPushButton::clicked, this, [this]() { ApplyPreset(PressurePreset::Soft); });
    connect(firm_button_, &QPushButton::clicked, this, [this]() { ApplyPreset(PressurePreset::Firm); });
    connect(clear, &QPushButton::clicked, pad_, &PressureTestPad::Clear);
    connect(pad_, &PressureTestPad::pressureSampled, this, &PressurePreferencesPage::ShowReadout);

    SetCurve(edited_);
}

void PressurePreferencesPage::SetCurve(const std::vector<CurvePoint>& curve) {
    if (!IsValidPressureCurve(curve)) {
        return;
    }
    edited_ = curve;
    if (editor_->Curve() != curve) {
        editor_->SetCurve(curve);
    }
    pad_->SetCurve(curve);
}

void PressurePreferencesPage::ApplyPreset(PressurePreset preset) {
    SetCurve(PressurePresetCurve(preset));
}

QPushButton* PressurePreferencesPage::PresetButton(PressurePreset preset) const {
    switch (preset) {
        case PressurePreset::Soft: return soft_button_;
        case PressurePreset::Firm: return firm_button_;
        case PressurePreset::Linear: break;
    }
    return linear_button_;
}

void PressurePreferencesPage::ShowReadout(double raw, double adjusted) {
    readout_->setText(UiText::tr("Força da caneta %1% → pressão do traço %2%")
                          .arg(ToPercent(raw))
                          .arg(ToPercent(adjusted)));
}

} // namespace Draw
