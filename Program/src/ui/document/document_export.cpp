// DocumentController — "Exportar Imagem" (F42): abre o diálogo com uma cópia do documento de agora. Só lê
// o documento; vale também numa sala do Draw Coop (cada um exporta a sua cópia). Separado de
// document_controller.cpp (teto G5).
#include "document_controller.hpp"
#include "../canvas/canvas_stroke_handler.hpp"
#include "../dialogs/export_dialog.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../main_window/startmain.h"
#include "../../core/canvas/canvas_snapshot.hpp"
#include "../common/ui_text.hpp"
#include <QFileInfo>
#include <QStandardPaths>

namespace Draw {

namespace {

// Lado maior da miniatura da prévia: o dobro do espaço dela, para telas de alta densidade.
constexpr int kPreviewThumbnailPx = 640;

// A última pasta usada; na primeira vez, a do documento; sem nenhuma das duas, a de imagens.
QString SuggestedFolder(const ExportSettings& last, const QString& document_path) {
    const QString used = QString::fromStdString(last.folder);
    if (!used.isEmpty() && QFileInfo(used).isDir()) {
        return used;
    }
    return document_path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                                   : QFileInfo(document_path).absolutePath();
}

// O nome inteiro do arquivo, com espaços e pontos; sem arquivo, o título da aba.
QString SuggestedName(const QString& title, const QString& document_path) {
    const QString name = QFileInfo(document_path.isEmpty() ? title : document_path).completeBaseName();
    return name.isEmpty() ? UiText::tr("imagem") : name;
}

} // namespace

void DocumentController::ExportImage(StartMain& window) {
    CanvasStrokeHandler::SettleAllStrokes(*window.GetCanvasWidget());   // a imagem leva o traço inteiro
    if (!window.canvas_) {
        return;
    }
    const int doc_index = window.doc_tabs_ ? window.doc_tabs_->currentIndex() : 0;
    const bool known = doc_index >= 0 && doc_index < static_cast<int>(window.docs_.size());
    const LayerPanelWidget* panel = window.GetLayerPanelWidget();
    const ExportSettings last = window.settings_store_.Settings().export_options;

    ExportDialog::Source source;
    source.document = ShareCanvasSnapshot(*window.canvas_);
    if (!source.document) {
        return;
    }
    source.thumbnail = window.GetCanvasWidget()->GetThumbnailImage(kPreviewThumbnailPx, kPreviewThumbnailPx);
    source.selected_ids = panel ? panel->SelectionState().SelectedIds() : std::vector<int>{};
    source.name = known ? SuggestedName(window.docs_[doc_index].title, window.docs_[doc_index].file_path)
                        : UiText::tr("imagem");
    source.folder = SuggestedFolder(last, known ? window.docs_[doc_index].file_path : QString());

    ExportDialog dialog(last, std::move(source), &window);
    dialog.exec();
    if (dialog.HasExported()) {
        window.settings_store_.UpdateExportOptions(dialog.Settings());
    }
}

} // namespace Draw
