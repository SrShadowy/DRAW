#include "brush_sensors_form.hpp"
#include "ui_brush_sensors_form.h"

namespace Draw {

namespace {

constexpr double kPercent = 100;

// Curvas prontas em pontos percentuais (entrada, efeito).
std::vector<CurvePoint> Curve(std::initializer_list<std::pair<int, int>> percent_points) {
    std::vector<CurvePoint> curve;
    for (const auto& [x, y] : percent_points) {
        curve.push_back({x / kPercent, y / kPercent});
    }
    return curve;
}

// O que a ligação faz, em palavras (a dica embaixo da curva).
QString HintFor(SensorTarget target) {
    switch (target) {
        case SensorTarget::Rotation:
            return QObject::tr("Rotação soma: o alto da curva é uma volta inteira (360°).");
        case SensorTarget::Hue:
            return QObject::tr("Matiz soma: o alto da curva dá a volta toda no círculo de cores (360°).");
        default:
            return QObject::tr("Multiplica o valor do pincel: no alto da curva fica como está, embaixo some.");
    }
}

} // namespace

BrushSensorsForm::BrushSensorsForm(QWidget* parent)
    : QWidget(parent), ui_(std::make_unique<Ui::BrushSensorsForm>()) {
    ui_->setupUi(this);
    connect(ui_->listSensors, &QListWidget::currentRowChanged, this, [this]() { ShowCurrent(); });
    connect(ui_->comboTarget, &QComboBox::currentIndexChanged, this, [this]() { OnLinkEdited(); });
    connect(ui_->comboInput, &QComboBox::currentIndexChanged, this, [this]() { OnLinkEdited(); });
    connect(ui_->curveEditor, &BrushCurveEditor::curveChanged, this, &BrushSensorsForm::ApplyCurve);
    connect(ui_->btnAddSensor, &QPushButton::clicked, this, [this]() {
        if (links_.size() >= kMaxSensorLinks) {
            return;
        }
        links_.push_back(SensorLink{});
        RebuildList();
        ui_->listSensors->setCurrentRow(static_cast<int>(links_.size()) - 1);
        emit sensorsChanged(links_);
    });
    connect(ui_->btnRemoveSensor, &QPushButton::clicked, this, [this]() {
        const int row = Current();
        if (row < 0) {
            return;
        }
        links_.erase(links_.begin() + row);
        RebuildList();
        ui_->listSensors->setCurrentRow(std::min(row, static_cast<int>(links_.size()) - 1));
        emit sensorsChanged(links_);
    });
    connect(ui_->btnCurveLinear, &QPushButton::clicked, this, [this]() { ApplyCurve(Curve({{0, 0}, {100, 100}})); });
    connect(ui_->btnCurveInverted, &QPushButton::clicked, this, [this]() { ApplyCurve(Curve({{0, 100}, {100, 0}})); });
    connect(ui_->btnCurveSmooth, &QPushButton::clicked, this,
            [this]() { ApplyCurve(Curve({{0, 0}, {25, 10}, {50, 50}, {75, 90}, {100, 100}})); });
    connect(ui_->btnCurveStep, &QPushButton::clicked, this,
            [this]() { ApplyCurve(Curve({{0, 0}, {50, 0}, {50, 100}, {100, 100}})); });
    RebuildList();
}

BrushSensorsForm::~BrushSensorsForm() = default;

void BrushSensorsForm::SetSensors(const std::vector<SensorLink>& links) {
    links_ = links;
    RebuildList();
    ui_->listSensors->setCurrentRow(links_.empty() ? -1 : 0);
    ShowCurrent();
}

int BrushSensorsForm::Current() const {
    const int row = ui_->listSensors->currentRow();
    return (row >= 0 && row < static_cast<int>(links_.size())) ? row : -1;
}

void BrushSensorsForm::RebuildList() {
    loading_ = true;
    const int keep = ui_->listSensors->currentRow();
    ui_->listSensors->clear();
    for (const SensorLink& link : links_) {
        ui_->listSensors->addItem(tr("%1 ← %2")
                                      .arg(ui_->comboTarget->itemText(static_cast<int>(link.target)),
                                           ui_->comboInput->itemText(static_cast<int>(link.input))));
    }
    ui_->listSensors->setCurrentRow(std::min(keep, static_cast<int>(links_.size()) - 1));
    ui_->btnAddSensor->setEnabled(links_.size() < kMaxSensorLinks);
    loading_ = false;
    ShowCurrent();
}

void BrushSensorsForm::ShowCurrent() {
    if (loading_) {
        return;
    }
    const int row = Current();
    ui_->sensorBox->setEnabled(row >= 0);
    ui_->btnRemoveSensor->setEnabled(row >= 0);
    const SensorLink shown = row >= 0 ? links_[static_cast<size_t>(row)] : SensorLink{};
    loading_ = true;
    ui_->comboTarget->setCurrentIndex(static_cast<int>(shown.target));
    ui_->comboInput->setCurrentIndex(static_cast<int>(shown.input));
    ui_->curveEditor->SetCurve(shown.curve);
    ui_->labelSensorHint->setText(row >= 0 ? HintFor(shown.target)
                                           : tr("Sem sensores: o pincel usa só os valores da esquerda."));
    loading_ = false;
}

void BrushSensorsForm::OnLinkEdited() {
    const int row = Current();
    if (loading_ || row < 0) {
        return;
    }
    SensorLink& link = links_[static_cast<size_t>(row)];
    link.target = static_cast<SensorTarget>(ui_->comboTarget->currentIndex());
    link.input = static_cast<SensorInput>(ui_->comboInput->currentIndex());
    ui_->listSensors->item(row)->setText(
        tr("%1 ← %2").arg(ui_->comboTarget->currentText(), ui_->comboInput->currentText()));
    ui_->labelSensorHint->setText(HintFor(link.target));
    emit sensorsChanged(links_);
}

void BrushSensorsForm::ApplyCurve(const std::vector<CurvePoint>& curve) {
    const int row = Current();
    if (loading_ || row < 0) {
        return;
    }
    links_[static_cast<size_t>(row)].curve = curve;
    if (ui_->curveEditor->Curve() != curve) {
        loading_ = true;
        ui_->curveEditor->SetCurve(curve);   // curva pronta: mostrar no editor
        loading_ = false;
    }
    emit sensorsChanged(links_);
}

} // namespace Draw
