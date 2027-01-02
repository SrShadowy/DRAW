#include "export_dialog.hpp"
#include "export_preview.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include "../common/ui_text.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kPercent = 100;
constexpr int kMaxDpi = 2400;
constexpr int kMaxListedFiles = 3;
constexpr int kTextColumnPx = 380;

QSpinBox* MakeSpin(QWidget* parent, const char* name, int low, int high, int value, const QString& suffix) {
    auto* spin = new QSpinBox(parent);
    spin->setObjectName(name);
    spin->setRange(low, high);
    spin->setValue(value);
    spin->setSuffix(suffix);
    return spin;
}

int Scaled(int side, double factor) {
    return std::max(1, static_cast<int>(std::lround(side * factor)));
}

QLabel* MakeNote(QWidget* parent, const char* name) {
    auto* label = new QLabel(parent);
    label->setObjectName(name);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);   // nome de camada ou pasta pode ter "<"
    return label;
}

} // namespace

ExportDialog::ExportDialog(const ExportSettings& initial, Source source, QWidget* parent)
    : QDialog(parent), source_(std::move(source)) {
    setWindowTitle(UiText::tr("Exportar Imagem"));
    ThemeProject::FilterModalTheme::Apply(this);

    const Color32 paper = source_.document->PaperColor();
    preview_ = new ExportPreview(source_.thumbnail, QSize(source_.document->Width(), source_.document->Height()),
                                 paper.a == 0 ? QColor(Qt::white) : QColor(paper.r, paper.g, paper.b), this);
    options_ = new QWidget(this);
    options_->setMinimumWidth(kTextColumnPx);
    options_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    form_ = new QFormLayout(options_);
    form_->setContentsMargins(0, 0, 0, 0);
    BuildImageOptions(initial);
    BuildDocumentOptions(initial);
    BuildLayerOptions(initial);
    BuildDestination();

    label_files_ = MakeNote(this, "exportFiles");
    label_result_ = MakeNote(this, "exportResult");
    label_result_->hide();
    progress_ = new QProgressBar(this);
    progress_->setObjectName("exportProgress");
    progress_->hide();

    btn_open_folder_ = new QPushButton(UiText::tr("Abrir pasta"), this);
    btn_open_folder_->setObjectName("exportOpenFolder");
    btn_open_folder_->hide();
    btn_close_ = new QPushButton(UiText::tr("Fechar"), this);
    btn_close_->setObjectName("cancelBtn");
    btn_export_ = new QPushButton(UiText::tr("Exportar"), this);
    btn_export_->setObjectName("exportStart");
    btn_export_->setDefault(true);
    for (QPushButton* other : {btn_open_folder_, btn_close_}) {
        other->setAutoDefault(false);
    }
    auto* buttons = new QHBoxLayout();
    buttons->addWidget(btn_open_folder_);
    buttons->addStretch(1);
    buttons->addWidget(btn_close_);
    buttons->addWidget(btn_export_);

    auto* side = new QVBoxLayout();
    side->addWidget(options_);
    side->addWidget(label_files_);
    side->addStretch(1);
    side->addWidget(progress_);
    side->addWidget(label_result_);
    side->addLayout(buttons);
    auto* layout = new QHBoxLayout(this);
    layout->addWidget(preview_, 1);
    layout->addLayout(side);

    connect(btn_export_, &QPushButton::clicked, this, &ExportDialog::StartExport);
    connect(btn_close_, &QPushButton::clicked, this, &ExportDialog::reject);
    connect(&progress_timer_, &QTimer::timeout, this, &ExportDialog::ShowProgress);
    UpdateState();
}

void ExportDialog::BuildImageOptions(const ExportSettings& initial) {
    combo_format_ = new QComboBox(options_);
    combo_format_->setObjectName("exportFormat");
    combo_format_->addItem("PNG", static_cast<int>(ExportFormat::Png));
    combo_format_->addItem("JPEG", static_cast<int>(ExportFormat::Jpeg));
    combo_format_->addItem("BMP", static_cast<int>(ExportFormat::Bmp));
    combo_format_->addItem(UiText::tr("PSD (com as camadas)"), static_cast<int>(ExportFormat::Psd));
    combo_format_->addItem(UiText::tr("PSB (Photoshop, documento grande)"), static_cast<int>(ExportFormat::Psb));
    combo_format_->addItem("PDF", static_cast<int>(ExportFormat::Pdf));
    combo_format_->setCurrentIndex(std::max(0, combo_format_->findData(static_cast<int>(initial.format))));
    form_->addRow(UiText::tr("Formato:", "arquivo"), combo_format_);

    spin_quality_ = MakeSpin(options_, "exportQuality", 1, kPercent, initial.jpeg_quality, "%");
    form_->addRow(UiText::tr("Qualidade:"), spin_quality_);

    check_transparent_ = new QCheckBox(UiText::tr("Fundo transparente (sem o papel)"), options_);
    check_transparent_->setObjectName("exportTransparent");
    check_transparent_->setToolTip(UiText::tr("O papel fica de fora e o que não foi pintado sai transparente. Só no PNG."));
    check_transparent_->setChecked(initial.transparent);
    form_->addRow(QString(), check_transparent_);

    // A escala lembrada pode não caber neste documento.
    const int width = source_.document->Width();
    const int height = source_.document->Height();
    const int longest = std::max(width, height);
    const int max_percent = std::clamp(static_cast<int>(static_cast<int64_t>(kMaxExportSidePx) * kPercent / longest),
                                       kPercent, kMaxExportScalePercent);
    const double most = max_percent / static_cast<double>(kPercent);
    const int percent = std::min(initial.scale_percent, max_percent);
    spin_percent_ = MakeSpin(options_, "exportScale", kMinExportScalePercent, max_percent, percent, "%");
    spin_width_ = MakeSpin(options_, "exportWidth", 1, Scaled(width, most), width, " px");
    spin_height_ = MakeSpin(options_, "exportHeight", 1, Scaled(height, most), height, " px");
    size_row_ = new QHBoxLayout();
    size_row_->addWidget(spin_percent_, 1);
    size_row_->addWidget(spin_width_, 1);
    size_row_->addWidget(new QLabel("×", options_));
    size_row_->addWidget(spin_height_, 1);
    form_->addRow(UiText::tr("Tamanho:"), size_row_);
    SyncSizeFrom(spin_percent_);

    spin_dpi_ = MakeSpin(options_, "exportDpi", 1, kMaxDpi,
                         static_cast<int>(std::lround(source_.document->DPI())), " DPI");
    spin_dpi_->setToolTip(UiText::tr("Resolução gravada no arquivo: define o tamanho ao imprimir, não muda os pixels."));
    form_->addRow(UiText::tr("Impressão:"), spin_dpi_);

    connect(combo_format_, &QComboBox::currentIndexChanged, this, [this]() { UpdateState(); });
    connect(check_transparent_, &QCheckBox::toggled, this, [this]() { UpdateState(); });
    for (QSpinBox* spin : {spin_percent_, spin_width_, spin_height_}) {
        connect(spin, &QSpinBox::valueChanged, this, [this, spin]() { SyncSizeFrom(spin); });
    }
}

void ExportDialog::BuildLayerOptions(const ExportSettings& initial) {
    radio_whole_ = new QRadioButton(UiText::tr("Imagem inteira (um arquivo)"), options_);
    radio_layers_ = new QRadioButton(UiText::tr("Camada por camada (um arquivo por camada)"), options_);
    radio_whole_->setObjectName("exportWhole");
    radio_layers_->setObjectName("exportPerLayer");
    radio_layers_->setToolTip(UiText::tr("Cada camada sozinha, com a opacidade e a máscara dela. Pastas viram prefixo "
                              "no nome (\"Pasta - Camada\"); modo de mesclagem e recorte não saem."));
    (initial.per_layer ? radio_layers_ : radio_whole_)->setChecked(true);
    form_->addRow(UiText::tr("O que sai:"), radio_whole_);
    form_->addRow(QString(), radio_layers_);

    combo_scope_ = new QComboBox(options_);
    combo_scope_->setObjectName("exportScope");
    combo_scope_->addItem(UiText::tr("Visíveis"), static_cast<int>(LayerExportScope::Visible));
    combo_scope_->addItem(UiText::tr("Todas"), static_cast<int>(LayerExportScope::All));
    combo_scope_->addItem(UiText::tr("Selecionadas no painel"), static_cast<int>(LayerExportScope::Selected));
    const bool scope_exists = initial.scope != LayerExportScope::Selected || !source_.selected_ids.empty();
    combo_scope_->setCurrentIndex(scope_exists ? combo_scope_->findData(static_cast<int>(initial.scope)) : 0);
    if (auto* model = qobject_cast<QStandardItemModel*>(combo_scope_->model())) {
        const int row = combo_scope_->findData(static_cast<int>(LayerExportScope::Selected));
        model->item(row)->setEnabled(!source_.selected_ids.empty());
    }
    form_->addRow(UiText::tr("Camadas:"), combo_scope_);

    connect(radio_layers_, &QRadioButton::toggled, this, [this]() { UpdateState(); });
    connect(combo_scope_, &QComboBox::currentIndexChanged, this, [this]() { UpdateState(); });
}

void ExportDialog::BuildDestination() {
    edit_name_ = new QLineEdit(source_.name, options_);
    edit_name_->setObjectName("exportName");
    form_->addRow(UiText::tr("Nome:"), edit_name_);
    edit_folder_ = new QLineEdit(QDir::toNativeSeparators(source_.folder), options_);
    edit_folder_->setObjectName("exportFolder");
    auto* btn_choose = new QPushButton(UiText::tr("Escolher…"), options_);
    btn_choose->setAutoDefault(false);
    auto* folder_row = new QHBoxLayout();
    folder_row->addWidget(edit_folder_, 1);
    folder_row->addWidget(btn_choose);
    form_->addRow(UiText::tr("Pasta:"), folder_row);

    connect(btn_choose, &QPushButton::clicked, this, &ExportDialog::ChooseFolder);
    connect(edit_name_, &QLineEdit::textChanged, this, [this]() { UpdateState(); });
    connect(edit_folder_, &QLineEdit::textChanged, this, [this]() { UpdateState(); });
}

// Porcentagem, largura e altura andam juntas, sempre na proporção do documento.
void ExportDialog::SyncSizeFrom(const QSpinBox* edited) {
    const int width = source_.document->Width();
    const int height = source_.document->Height();
    double factor = spin_percent_->value() / static_cast<double>(kPercent);
    if (edited == spin_width_) {
        factor = static_cast<double>(spin_width_->value()) / width;
    } else if (edited == spin_height_) {
        factor = static_cast<double>(spin_height_->value()) / height;
    }
    const auto set = [edited](QSpinBox* spin, int value) {
        if (spin != edited) {   // o campo em edição fica com o que a pessoa digitou
            const QSignalBlocker block(spin);
            spin->setValue(value);
        }
    };
    set(spin_percent_, static_cast<int>(std::lround(factor * kPercent)));
    set(spin_width_, Scaled(width, factor));
    set(spin_height_, Scaled(height, factor));
}

void ExportDialog::ChooseFolder() {
    const QString folder = QFileDialog::getExistingDirectory(this, UiText::tr("Pasta da exportação"), edit_folder_->text());
    if (!folder.isEmpty()) {
        edit_folder_->setText(QDir::toNativeSeparators(folder));
    }
}

ExportSettings ExportDialog::Settings() const {
    ExportSettings settings;
    settings.format = static_cast<ExportFormat>(combo_format_->currentData().toInt());
    settings.transparent = check_transparent_->isChecked();
    settings.per_layer = radio_layers_->isChecked();
    settings.scope = static_cast<LayerExportScope>(combo_scope_->currentData().toInt());
    settings.scale_percent = spin_percent_->value();
    settings.jpeg_quality = spin_quality_->value();
    ReadDocumentOptions(settings);
    settings.folder = QDir::fromNativeSeparators(edit_folder_->text().trimmed()).toStdString();
    return settings;
}

ExportJob ExportDialog::Job() const {
    ExportJob job;
    job.settings = Settings();
    const bool whole_document = FormatKeepsLayers(job.settings.format);
    job.settings.per_layer = job.settings.per_layer && !whole_document;   // as camadas já vão no arquivo
    job.width = whole_document ? source_.document->Width() : spin_width_->value();
    job.height = whole_document ? source_.document->Height() : spin_height_->value();
    job.dpi = spin_dpi_->value();
    job.folder = job.settings.folder;
    // "desenho.png" digitado inteiro não vira "desenho.png.png".
    QString name = edit_name_->text().trimmed();
    const QString extension = ExportExtension(job.settings.format);
    if (name.endsWith(extension, Qt::CaseInsensitive)) {
        name.chop(extension.size());
    }
    job.name = name.toStdString();
    if (job.settings.per_layer) {
        job.layers = PlanLayerExport(*source_.document, job.settings.scope, source_.selected_ids);
    }
    return job;
}

void ExportDialog::UpdateState() {
    if (!label_files_) {
        return;   // ainda montando
    }
    const auto format = static_cast<ExportFormat>(combo_format_->currentData().toInt());
    const bool whole_document = FormatKeepsLayers(format);
    const bool named_sheet = format == ExportFormat::Pdf &&
                             static_cast<PdfPageSize>(combo_page_->currentData().toInt()) != PdfPageSize::Drawing;
    label_result_->hide();   // o resultado anterior não é desta escolha
    btn_open_folder_->hide();
    // Só fica à vista o que vale para a escolha. PSD e PSB levam as camadas, no tamanho e na
    // resolução do documento; numa folha com nome, quem manda no tamanho impresso é ela.
    form_->setRowVisible(spin_quality_, format == ExportFormat::Jpeg);
    form_->setRowVisible(check_transparent_, FormatKeepsAlpha(format));
    form_->setRowVisible(size_row_, !whole_document);
    form_->setRowVisible(spin_dpi_, !whole_document && !named_sheet);
    form_->setRowVisible(radio_whole_, !whole_document);
    form_->setRowVisible(radio_layers_, !whole_document);
    form_->setRowVisible(combo_scope_, !whole_document && radio_layers_->isChecked());
    ShowDocumentOptions(format);
    preview_->SetTransparent(FormatKeepsAlpha(format) && check_transparent_->isChecked());

    const ExportJob job = Job();
    const std::vector<std::string> paths = ExportJobPaths(job);
    QString files;
    bool ready = false;
    if (paths.empty()) {
        files = UiText::tr("Nenhuma camada para exportar com essa escolha.");
    } else if (job.name.empty() && !job.settings.per_layer) {
        files = UiText::tr("Escreva um nome para o arquivo.");
    } else if (job.folder.empty() || !QFileInfo(QString::fromStdString(job.folder)).isDir()) {
        files = UiText::tr("Escolha uma pasta que exista.");
    } else {
        QStringList names;
        for (size_t i = 0; i < paths.size() && names.size() < kMaxListedFiles; ++i) {
            names << QFileInfo(QString::fromStdString(paths[i])).fileName();
        }
        ready = true;
        files = paths.size() == 1 ? UiText::tr("Vai gravar: ") + names.front()
                                  : UiText::tr("Vai gravar %1 arquivos: %2").arg(paths.size()).arg(names.join(", "));
        files += static_cast<int>(paths.size()) > kMaxListedFiles ? "…" : "";
    }
    const int pages = ExportJobSteps(job);
    if (ready && format == ExportFormat::Pdf && pages > 1) {
        files += UiText::tr(" (%1 páginas, da camada de baixo para a de cima)").arg(pages);
    }
    label_files_->setText(files);
    btn_export_->setEnabled(ready);
    GrowToFit();
}

// O texto que quebra em várias linhas não entra no tamanho mínimo da janela: sem isto espremeria o resto.
void ExportDialog::GrowToFit() {
    if (!isVisible()) {
        return;
    }
    layout()->activate();
    const int needed = layout()->totalHeightForWidth(width());
    if (needed > height()) {
        resize(width(), needed);
    }
}

} // namespace Draw
