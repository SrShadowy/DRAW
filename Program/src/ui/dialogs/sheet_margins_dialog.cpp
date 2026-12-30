#include "sheet_margins_dialog.hpp"
#include "margin_models.hpp"
#include "ui_sheet_margins_dialog.h"
#include "../common/ui_text.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include <QInputDialog>
#include <QScopedValueRollback>
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

constexpr int kDecimals[kMarginUnitCount] = {0, 2, 3};   // px, mm, cm
constexpr double kMmPerCm = 10;
constexpr double kSteps[kMarginUnitCount] = {10, 1, 1 / kMmPerCm};
constexpr const char* kSuffixes[kMarginUnitCount] = {" px", " mm", " cm"};

} // namespace

SheetMarginsDialog::SheetMarginsDialog(const SheetMargins& margins, std::vector<MarginTemplate> own, int32_t width,
                                       int32_t height, double dpi, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::SheetMarginsDialog>()), own_(std::move(own)), width_(width),
      height_(height), dpi_(dpi) {
    ui_->setupUi(this);
    ThemeProject::FilterModalTheme::Apply(this);
    if (QPushButton* cancel = ui_->buttonBox->button(QDialogButtonBox::Cancel)) {
        cancel->setObjectName("cancelBtn");
    }
    sides_ = {ui_->spinTop, ui_->spinBottom, ui_->spinLeft, ui_->spinRight};
    for (QDoubleSpinBox* spin : {sides_[0], sides_[1], sides_[2], sides_[3], ui_->spinBleed}) {
        spin->setRange(0, kMaxMarginValue);
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this, spin]() { OnValueChanged(spin); });
    }
    RefreshModels();
    Show(margins);
    connect(ui_->comboModel, &QComboBox::currentIndexChanged, this, &SheetMarginsDialog::OnModelChosen);
    connect(ui_->comboUnit, &QComboBox::currentIndexChanged, this, &SheetMarginsDialog::OnUnitChosen);
    connect(ui_->checkSame, &QCheckBox::toggled, this, [this]() { OnValueChanged(sides_[0]); });
    connect(ui_->btnSaveModel, &QPushButton::clicked, this, &SheetMarginsDialog::AskNameAndSave);
    connect(ui_->btnDeleteModel, &QPushButton::clicked, this, &SheetMarginsDialog::DeleteModel);
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

SheetMarginsDialog::~SheetMarginsDialog() = default;

SheetMargins SheetMarginsDialog::Margins() const {
    return SheetMargins{unit_,
                        sides_[0]->value(),
                        sides_[1]->value(),
                        sides_[2]->value(),
                        sides_[3]->value(),
                        ui_->spinBleed->value()};
}

void SheetMarginsDialog::ShowUnit(MarginUnit unit) {
    unit_ = unit;
    const auto index = static_cast<size_t>(unit);
    ui_->comboUnit->setCurrentIndex(static_cast<int>(index));
    for (QDoubleSpinBox* spin : {sides_[0], sides_[1], sides_[2], sides_[3], ui_->spinBleed}) {
        spin->setDecimals(kDecimals[index]);
        spin->setSingleStep(kSteps[index]);
        spin->setSuffix(QString::fromLatin1(kSuffixes[index]));
    }
}

void SheetMarginsDialog::Show(const SheetMargins& margins) {
    {
        const QScopedValueRollback<bool> showing(showing_, true);
        ShowUnit(margins.unit);
        sides_[0]->setValue(margins.top);
        sides_[1]->setValue(margins.bottom);
        sides_[2]->setValue(margins.left);
        sides_[3]->setValue(margins.right);
        ui_->spinBleed->setValue(margins.bleed);
        ui_->checkSame->setChecked(margins.top == margins.bottom && margins.top == margins.left &&
                                   margins.top == margins.right);
    }
    Changed();
}

void SheetMarginsDialog::Changed() {
    const SheetMargins margins = Margins();
    MarginModels::Select(*ui_->comboModel, margins, own_);
    bool is_own = false;
    static_cast<void>(MarginModels::Chosen(*ui_->comboModel, own_, &is_own));
    ui_->btnDeleteModel->setEnabled(is_own);
    ui_->btnSaveModel->setEnabled(!margins.Empty() && (is_own || own_.size() < kMaxMarginTemplates));

    const MarginLines lines = MarginLinesOf(margins, width_, height_, dpi_);
    const bool sides = margins.top > 0 || margins.bottom > 0 || margins.left > 0 || margins.right > 0;
    const bool fits = (margins.bleed <= 0 || lines.cut) && (!sides || lines.safe);
    ui_->labelStatus->setText(fits ? UiText::tr("As linhas são só referência na tela: não saem na imagem exportada.")
                                   : UiText::tr("Estas medidas não cabem na folha."));
    emit marginsChanged(margins);
}

void SheetMarginsDialog::OnValueChanged(QDoubleSpinBox* source) {
    if (showing_) {
        return;
    }
    if (ui_->checkSame->isChecked() && source != ui_->spinBleed) {
        const QScopedValueRollback<bool> showing(showing_, true);
        for (QDoubleSpinBox* side : sides_) {
            side->setValue(source->value());
        }
    }
    Changed();
}

void SheetMarginsDialog::OnUnitChosen() {
    if (showing_) {
        return;
    }
    // A margem fica onde está: só o número muda de unidade.
    const auto unit = static_cast<MarginUnit>(ui_->comboUnit->currentIndex());
    const double factor = MarginUnitPx(unit_, dpi_) / MarginUnitPx(unit, dpi_);
    SheetMargins margins = Margins();
    margins.unit = unit;
    for (double* value : {&margins.top, &margins.bottom, &margins.left, &margins.right, &margins.bleed}) {
        *value *= factor;
    }
    Show(margins);
}

void SheetMarginsDialog::OnModelChosen() {
    if (const MarginTemplate* model = MarginModels::Chosen(*ui_->comboModel, own_)) {
        Show(SheetMargins(model->margins));
    }
}

void SheetMarginsDialog::RefreshModels() {
    MarginModels::Fill(*ui_->comboModel, UiText::tr("Personalizado"), own_);
}

void SheetMarginsDialog::AskNameAndSave() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, UiText::tr("Salvar Modelo de Margem"),
                                               UiText::tr("Nome do modelo:"), QLineEdit::Normal, {}, &ok);
    if (ok) {
        SaveModel(name);
    }
}

void SheetMarginsDialog::SaveModel(const QString& name) {
    QString trimmed = name.trimmed();
    while (static_cast<size_t>(trimmed.toUtf8().size()) > kMaxMarginTemplateNameBytes) {
        trimmed.chop(1);
    }
    if (trimmed.isEmpty()) {
        return;
    }
    const MarginTemplate model{trimmed.toStdString(), Margins()};
    const auto it = std::find_if(own_.begin(), own_.end(),
                                 [&model](const MarginTemplate& other) { return other.name == model.name; });
    if (it != own_.end()) {
        *it = model;
    } else if (own_.size() < kMaxMarginTemplates) {
        own_.push_back(model);
    }
    RefreshModels();
    Changed();
    emit modelsChanged(own_);
}

void SheetMarginsDialog::DeleteModel() {
    bool is_own = false;
    const MarginTemplate* model = MarginModels::Chosen(*ui_->comboModel, own_, &is_own);
    if (!model || !is_own) {
        return;
    }
    own_.erase(own_.begin() + (model - own_.data()));
    RefreshModels();
    Changed();
    emit modelsChanged(own_);
}

} // namespace Draw
