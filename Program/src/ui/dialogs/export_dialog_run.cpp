// ExportDialog — a exportação em si: confirmar, rodar em segundo plano, mostrar o andamento e o
// resultado. O formulário fica em export_dialog.cpp (teto G5).
#include "export_dialog.hpp"
#include "../document/save_format_warnings.hpp"
#include "../common/ui_text.hpp"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QThreadPool>
#include <QUrl>

namespace Draw {

namespace {

// Quantos arquivos com problema o resultado lista pelo nome.
constexpr int kMaxListedFailures = 5;
constexpr int kProgressIntervalMs = 100;

} // namespace

ExportDialog::~ExportDialog() {
    if (control_) {
        control_->cancel = true;   // a thread segura a própria cópia do documento e do controle
    }
}

bool ExportDialog::ConfirmStart(const ExportJob& job) {
    const std::vector<std::string> paths = ExportJobPaths(job);
    if (job.settings.format == ExportFormat::Psd &&
        !ConfirmFormatCompatibility(this, QString::fromStdString(paths.front()), *source_.document)) {
        return false;
    }
    int existing = 0;
    for (const std::string& path : paths) {
        existing += QFileInfo::exists(QString::fromStdString(path)) ? 1 : 0;
    }
    if (existing == 0) {
        return true;
    }
    const QString text = paths.size() == 1
        ? QFileInfo(QString::fromStdString(paths.front())).fileName() + UiText::tr(" já existe nessa pasta. Substituir?")
        : UiText::tr("%1 arquivo(s) com o mesmo nome já existem nessa pasta. Substituir?").arg(existing);
    return QMessageBox::question(this, UiText::tr("Exportar Imagem"), text) == QMessageBox::Yes;
}

void ExportDialog::StartExport() {
    if (control_ || !btn_export_->isEnabled()) {
        return;
    }
    ExportJob job = Job();
    if (!ConfirmStart(job)) {
        return;
    }
    has_exported_ = true;
    control_ = std::make_shared<ExportControl>();
    options_->setEnabled(false);
    btn_export_->hide();
    btn_open_folder_->hide();
    label_result_->hide();
    btn_close_->setText(UiText::tr("Cancelar"));
    // Um arquivo só não tem meio do caminho para mostrar: a barra fica andando.
    const int files = static_cast<int>(ExportJobPaths(job).size());
    progress_->setRange(0, files > 1 ? files : 0);
    progress_->setValue(0);
    progress_->show();
    GrowToFit();
    progress_timer_.start(kProgressIntervalMs);

    QPointer<ExportDialog> safe_this(this);
    QThreadPool::globalInstance()->start(
        [safe_this, job = std::move(job), control = control_, document = source_.document]() mutable {
            const ExportOutcome outcome = RunExportJob(*document, job, *control);
            QObject* app = QCoreApplication::instance();
            if (!app) {
                return;   // aplicação em destruição
            }
            // O documento volta junto e é liberado na thread da interface (contrato de ShareCanvasSnapshot).
            QMetaObject::invokeMethod(app, [safe_this, outcome, folder = QString::fromStdString(job.folder),
                                            released = std::move(document)]() {
                if (safe_this) {
                    safe_this->FinishExport(outcome, folder);
                }
            });
        });
}

void ExportDialog::ShowProgress() {
    if (control_ && progress_->maximum() > 0) {
        progress_->setValue(control_->done);
    }
}

void ExportDialog::reject() {
    if (!control_) {
        QDialog::reject();
        return;
    }
    control_->cancel = true;
    btn_close_->setText(UiText::tr("Cancelando…"));
    btn_close_->setEnabled(false);
}

void ExportDialog::FinishExport(const ExportOutcome& outcome, const QString& folder) {
    progress_timer_.stop();
    control_.reset();
    progress_->hide();
    options_->setEnabled(true);
    btn_export_->show();
    btn_close_->setEnabled(true);
    btn_close_->setText(UiText::tr("Fechar"));
    UpdateState();

    QString text = outcome.written == 1 ? UiText::tr("1 arquivo exportado")
                                        : UiText::tr("%1 arquivos exportados").arg(outcome.written);
    text += " em " + QDir::toNativeSeparators(folder) + ".";
    if (outcome.cancelled) {
        text = outcome.written == 0 ? UiText::tr("Exportação cancelada. Nada foi gravado.")
                                    : UiText::tr("Exportação cancelada. ") + text;
    } else if (!outcome.failed.empty()) {
        text = outcome.written == 0 ? UiText::tr("Não deu para gravar:") : text + UiText::tr(" Não deu para gravar:");
        for (size_t i = 0; i < outcome.failed.size() && static_cast<int>(i) < kMaxListedFailures; ++i) {
            text += "\n" + QFileInfo(QString::fromStdString(outcome.failed[i])).fileName();
        }
        const int hidden = static_cast<int>(outcome.failed.size()) - kMaxListedFailures;
        text += hidden > 0 ? UiText::tr("\ne mais %1").arg(hidden) : QString();
    }
    label_result_->setText(text);
    label_result_->show();
    btn_open_folder_->setVisible(outcome.written > 0);
    GrowToFit();
    disconnect(btn_open_folder_, nullptr, this, nullptr);
    connect(btn_open_folder_, &QPushButton::clicked, this,
            [folder]() { QDesktopServices::openUrl(QUrl::fromLocalFile(folder)); });
}

} // namespace Draw
