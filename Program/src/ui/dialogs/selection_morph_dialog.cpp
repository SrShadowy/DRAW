#include "selection_morph_dialog.hpp"
#include "../../core/selection/selection.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include "../common/ui_text.hpp"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace Draw {

SelectionMorphDialog::SelectionMorphDialog(bool expand, QWidget* parent) : QDialog(parent) {
    setWindowTitle(expand ? UiText::tr("Expandir Seleção") : UiText::tr("Encolher Seleção"));
    ThemeProject::FilterModalTheme::Apply(this);

    auto* layout = new QVBoxLayout(this);

    auto* row = new QHBoxLayout();
    row->addWidget(new QLabel(UiText::tr("Pixels:"), this));
    spin_pixels_ = new QSpinBox(this);
    spin_pixels_->setRange(1, kMaxSelectionMorphPx);
    spin_pixels_->setValue(1);
    spin_pixels_->setToolTip(UiText::tr("Quantos pixels a borda cresce ou encolhe."));
    row->addWidget(spin_pixels_, 1);
    layout->addLayout(row);

    check_round_ = new QCheckBox(UiText::tr("Arredondar Canto."), this);
    check_round_->setToolTip(UiText::tr("Cantos convexos viram arcos: retângulo redondo ou borda em disco."));
    layout->addWidget(check_round_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Cancel)->setObjectName("cancelBtn");
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

int32_t SelectionMorphDialog::Pixels() const {
    return spin_pixels_ ? static_cast<int32_t>(spin_pixels_->value()) : 1;
}

bool SelectionMorphDialog::RoundCorner() const {
    return check_round_ && check_round_->isChecked();
}

} // namespace Draw
