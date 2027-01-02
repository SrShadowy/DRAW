// ExportDialog — opções dos formatos de documento: página e margem do PDF, profundidade do PSD e do PSB.
// Separado de export_dialog.cpp (teto G5).
#include "export_dialog.hpp"
#include "../common/ui_text.hpp"
#include <QComboBox>
#include <QFormLayout>
#include <QRadioButton>
#include <QSpinBox>
#include <algorithm>

namespace Draw {

void ExportDialog::BuildDocumentOptions(const ExportSettings& initial) {
    combo_depth_ = new QComboBox(options_);
    combo_depth_->setObjectName("exportDepth");
    combo_depth_->addItem(UiText::tr("8 bits por canal"), false);
    combo_depth_->addItem(UiText::tr("16 bits por canal"), true);
    combo_depth_->setToolTip(UiText::tr("O DRAW pinta em 8 bits: em 16 as cores são as mesmas e o arquivo fica maior. "
                                        "Serve para continuar o trabalho num programa que usa 16."));
    combo_depth_->setCurrentIndex(combo_depth_->findData(initial.psd_sixteen_bits));
    form_->addRow(UiText::tr("Profundidade:"), combo_depth_);

    combo_page_ = new QComboBox(options_);
    combo_page_->setObjectName("exportPage");
    combo_page_->addItem(UiText::tr("Do tamanho do desenho"), static_cast<int>(PdfPageSize::Drawing));
    combo_page_->addItem("A5", static_cast<int>(PdfPageSize::A5));
    combo_page_->addItem("A4", static_cast<int>(PdfPageSize::A4));
    combo_page_->addItem("A3", static_cast<int>(PdfPageSize::A3));
    combo_page_->addItem(UiText::tr("Carta"), static_cast<int>(PdfPageSize::Letter));
    combo_page_->setToolTip(UiText::tr("Numa folha com nome, o desenho entra inteiro e centrado, com a folha deitada ou em pé como ele."));
    combo_page_->setCurrentIndex(std::max(0, combo_page_->findData(static_cast<int>(initial.pdf_page))));
    form_->addRow(UiText::tr("Página:"), combo_page_);

    spin_margin_ = new QSpinBox(options_);
    spin_margin_->setObjectName("exportMargin");
    spin_margin_->setRange(0, kMaxPdfMarginMm);
    spin_margin_->setValue(initial.pdf_margin_mm);
    spin_margin_->setSuffix(" mm");
    form_->addRow(UiText::tr("Margem:"), spin_margin_);

    connect(combo_page_, &QComboBox::currentIndexChanged, this, [this]() { UpdateState(); });
}

void ExportDialog::ReadDocumentOptions(ExportSettings& settings) const {
    settings.psd_sixteen_bits = combo_depth_->currentData().toBool();
    settings.pdf_page = static_cast<PdfPageSize>(combo_page_->currentData().toInt());
    settings.pdf_margin_mm = spin_margin_->value();
}

void ExportDialog::ShowDocumentOptions(ExportFormat format) {
    const bool pdf = format == ExportFormat::Pdf;
    form_->setRowVisible(combo_depth_, FormatKeepsLayers(format));
    form_->setRowVisible(combo_page_, pdf);
    form_->setRowVisible(spin_margin_, pdf);
    radio_whole_->setText(pdf ? UiText::tr("Imagem inteira (uma página)") : UiText::tr("Imagem inteira (um arquivo)"));
    radio_layers_->setText(pdf ? UiText::tr("Camada por camada (uma página por camada)")
                               : UiText::tr("Camada por camada (um arquivo por camada)"));
}

} // namespace Draw
