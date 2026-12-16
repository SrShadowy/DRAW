#include "export_dialog.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include <QCheckBox>
#include <algorithm>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardItemModel>
#include <QVBoxLayout>

namespace Draw {

ExportDialog::ExportDialog(const ExportSettings& initial, bool has_selection, QWidget* parent)
    : QDialog(parent), has_selection_(has_selection) {
    setWindowTitle("Exportar Imagem");
    ThemeProject::FilterModalTheme::Apply(this);
    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    combo_format_ = new QComboBox(this);
    combo_format_->setObjectName("exportFormat");
    combo_format_->addItem("PNG", static_cast<int>(ExportFormat::Png));
    combo_format_->addItem("JPEG", static_cast<int>(ExportFormat::Jpeg));
    combo_format_->addItem("BMP", static_cast<int>(ExportFormat::Bmp));
    combo_format_->setCurrentIndex(std::max(0, combo_format_->findData(static_cast<int>(initial.format))));
    form->addRow("Formato:", combo_format_);
    layout->addLayout(form);

    check_transparent_ = new QCheckBox("Fundo transparente (sem o papel)", this);
    check_transparent_->setObjectName("exportTransparent");
    check_transparent_->setToolTip("O papel fica de fora e o que não foi pintado sai transparente. Só no PNG.");
    check_transparent_->setChecked(initial.transparent);
    layout->addWidget(check_transparent_);

    radio_whole_ = new QRadioButton("Imagem inteira (um arquivo)", this);
    radio_layers_ = new QRadioButton("Camada por camada (um arquivo por camada)", this);
    radio_whole_->setObjectName("exportWhole");
    radio_layers_->setObjectName("exportPerLayer");
    radio_layers_->setToolTip("Cada camada sozinha, com a opacidade e a máscara dela. Pastas viram prefixo "
                              "no nome (\"Pasta - Camada\"); modo de mesclagem e recorte não saem.");
    (initial.per_layer ? radio_layers_ : radio_whole_)->setChecked(true);
    layout->addWidget(radio_whole_);
    layout->addWidget(radio_layers_);

    combo_scope_ = new QComboBox(this);
    combo_scope_->setObjectName("exportScope");
    combo_scope_->addItem("Visíveis", static_cast<int>(LayerExportScope::Visible));
    combo_scope_->addItem("Todas", static_cast<int>(LayerExportScope::All));
    combo_scope_->addItem("Selecionadas no painel", static_cast<int>(LayerExportScope::Selected));
    combo_scope_->setCurrentIndex(std::max(0, combo_scope_->findData(static_cast<int>(initial.scope))));
    if (!has_selection_ && initial.scope == LayerExportScope::Selected) {
        combo_scope_->setCurrentIndex(0);
    }
    auto* scope_form = new QFormLayout();
    scope_form->addRow("Camadas:", combo_scope_);
    layout->addLayout(scope_form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText("Exportar…");
    buttons->button(QDialogButtonBox::Cancel)->setObjectName("cancelBtn");
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(combo_format_, &QComboBox::currentIndexChanged, this, [this]() { UpdateEnabled(); });
    connect(radio_layers_, &QRadioButton::toggled, this, [this]() { UpdateEnabled(); });
    UpdateEnabled();
}

void ExportDialog::UpdateEnabled() {
    const auto format = static_cast<ExportFormat>(combo_format_->currentData().toInt());
    check_transparent_->setEnabled(FormatKeepsAlpha(format));
    combo_scope_->setEnabled(radio_layers_->isChecked());
    // "Selecionadas" só com algo selecionado no painel.
    const int selected_row = combo_scope_->findData(static_cast<int>(LayerExportScope::Selected));
    if (auto* model = qobject_cast<QStandardItemModel*>(combo_scope_->model())) {
        model->item(selected_row)->setEnabled(has_selection_);
    }
}

ExportSettings ExportDialog::Settings() const {
    ExportSettings settings;
    settings.format = static_cast<ExportFormat>(combo_format_->currentData().toInt());
    settings.transparent = check_transparent_->isChecked();
    settings.per_layer = radio_layers_->isChecked();
    settings.scope = static_cast<LayerExportScope>(combo_scope_->currentData().toInt());
    return settings;
}

} // namespace Draw
