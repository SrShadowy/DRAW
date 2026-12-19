// DocumentController — "Exportar Imagem" (F42a/F42b): imagem inteira, com ou sem o papel, ou um
// arquivo por camada. Só lê o documento; vale também numa sala do Draw Coop (cada um exporta a sua
// cópia). Separado de document_controller.cpp (teto G5).
#include "document_controller.hpp"
#include "../canvas/canvas_stroke_handler.hpp"
#include "../dialogs/export_dialog.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../main_window/startmain.h"
#include "../../io/image_exporter.hpp"
#include "../../io/layer_export.hpp"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

namespace Draw {

namespace {

// Quantos arquivos com problema a mensagem final lista pelo nome.
constexpr int kMaxListedFailures = 5;

QString FileFilter(ExportFormat format) {
    switch (format) {
    case ExportFormat::Jpeg:
        return "Imagem JPEG (*.jpg *.jpeg)";
    case ExportFormat::Bmp:
        return "Bitmap (*.bmp)";
    case ExportFormat::Png:
        break;
    }
    return "Imagem PNG (*.png)";
}

void ExportWhole(QWidget* window, const Canvas& canvas, const ExportSettings& settings, const QString& base) {
    const QString extension = ExportExtension(settings.format);
    QString path = QFileDialog::getSaveFileName(window, "Exportar Imagem", base + extension, FileFilter(settings.format));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += extension;
    }
    const bool flatten_paper = !(settings.transparent && FormatKeepsAlpha(settings.format));
    if (IsOk(ImageExporter::Export(path.toStdString(), canvas, flatten_paper))) {
        QMessageBox::information(window, "Exportação Concluída", "Imagem exportada com sucesso:\n" + path);
    } else {
        QMessageBox::critical(window, "Erro na Exportação", "Falha ao renderizar e exportar a imagem.");
    }
}

void ExportPerLayer(QWidget* window, const Canvas& canvas, const ExportSettings& settings, const QString& base,
                    const std::vector<int>& selected_ids) {
    const auto entries = PlanLayerExport(canvas, settings.scope, selected_ids);
    if (entries.empty()) {
        QMessageBox::information(window, "Exportar Camadas", "Nenhuma camada para exportar com essa escolha.");
        return;
    }
    const QString folder = QFileDialog::getExistingDirectory(window, "Pasta para as camadas");
    if (folder.isEmpty()) {
        return;
    }
    const auto paths = LayerExportPaths(entries, folder.toStdString(), base.toStdString(), settings.format);
    int existing = 0;
    for (const std::string& path : paths) {
        existing += QFileInfo::exists(QString::fromStdString(path)) ? 1 : 0;
    }
    if (existing > 0) {
        const auto answer = QMessageBox::question(
            window, "Exportar Camadas",
            QString("%1 arquivo(s) com o mesmo nome já existem nessa pasta. Substituir?").arg(existing));
        if (answer != QMessageBox::Yes) {
            return;
        }
    }
    const LayerExportResult result = ExportLayersToFolder(canvas, entries, folder.toStdString(),
                                                          base.toStdString(), settings.format, settings.transparent);
    if (result.failed.empty()) {
        QMessageBox::information(window, "Exportação Concluída",
                                 QString("%1 camada(s) exportada(s) em:\n%2").arg(result.written).arg(folder));
        return;
    }
    QString list;
    for (size_t i = 0; i < result.failed.size() && static_cast<int>(i) < kMaxListedFailures; ++i) {
        list += "\n" + QFileInfo(QString::fromStdString(result.failed[i])).fileName();
    }
    QMessageBox::warning(window, "Exportação Incompleta",
                         QString("%1 camada(s) exportada(s); %2 falharam:%3")
                             .arg(result.written)
                             .arg(static_cast<int>(result.failed.size()))
                             .arg(list));
}

} // namespace

void DocumentController::ExportImage(StartMain& window) {
    CanvasStrokeHandler::SettleAllStrokes(*window.GetCanvasWidget());   // a imagem leva o traço inteiro
    if (!window.canvas_) {
        return;
    }
    const int doc_index = window.doc_tabs_ ? window.doc_tabs_->currentIndex() : 0;
    const LayerPanelWidget* panel = window.GetLayerPanelWidget();
    const std::vector<int> selected_ids = panel ? panel->SelectionState().SelectedIds() : std::vector<int>{};

    ExportDialog dialog(window.settings_store_.Settings().export_options, !selected_ids.empty(), &window);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const ExportSettings settings = dialog.Settings();
    window.settings_store_.UpdateExportOptions(settings);
    QString base = "imagem";
    if (doc_index >= 0 && doc_index < static_cast<int>(window.docs_.size())) {
        const QString title = QFileInfo(window.docs_[doc_index].title.section(' ', 0, 0)).baseName();
        base = title.isEmpty() ? base : title;
    }
    if (settings.per_layer) {
        ExportPerLayer(&window, *window.canvas_, settings, base, selected_ids);
    } else {
        ExportWhole(&window, *window.canvas_, settings, base);
    }
}

} // namespace Draw
