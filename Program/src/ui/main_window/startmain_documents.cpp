// StartMain — abas e ciclo de vida dos documentos: trocar e fechar aba, título, "modificado",
// autosave e os atalhos de arquivo (que repassam ao DocumentController).

#include "startmain.h"
#include <QTimer>
#include "../canvas/canvas_busy_overlay.hpp"
#include "../canvas/canvas_stroke_handler.hpp"
#include "../document/document_controller.hpp"
#include "../canvas/floating_canvas_controller.hpp"
#include "../canvas/floating_canvas_host.hpp"
#include "../layers/layer_thumbnail_service.hpp"
#include "../workspace/window_layout_builder.hpp"
#include "../document/history_panel_widget.hpp"
#include "../common/ui_text.hpp"
#include "../document/untitled_title.hpp"
#include "../../core/base/logger.hpp"
#include <QFileInfo>

namespace {

// "Abrir recente" também guarda as imagens importadas como camada. O último trabalho é o desenho mais
// novo que ainda existe; sem nenhum desenho na lista, a imagem mais nova. Vazio = nada para abrir.
QString LastWorkPath(const std::vector<std::string>& recent) {
    static const QStringList kDrawingSuffixes{"draw", "sai", "sai2", "psd", "psb", "kra"};
    QString newest_image;
    for (const std::string& entry : recent) {
        const QFileInfo file(QString::fromStdString(entry));
        if (!file.exists()) {
            continue;
        }
        if (kDrawingSuffixes.contains(file.suffix().toLower())) {
            return file.filePath();
        }
        if (newest_image.isEmpty()) {
            newest_image = file.filePath();
        }
    }
    return newest_image;
}

// Salvamento automático adiado por um traço em andamento: nova tentativa depois deste tempo.
constexpr int kAutosaveRetryMs = 2000;

} // namespace

void StartMain::OnTabChanged(int index) {
    if (index < 0 || index >= static_cast<int>(docs_.size())) {
        return;
    }
    Draw::LayerThumbnailService::ClearCache();
    // F11b: o canvas vivo vai para a janela do documento (principal ou flutuante) antes de trocar.
    Draw::FloatingCanvasController::PlaceCanvasForDocument(*this, index);
    canvas_ = docs_[index].canvas;
    if (!docs_[index].history) {
        docs_[index].history = std::make_shared<Draw::HistoryManager>();
    }
    canvas_widget_->SetCanvas(canvas_, docs_[index].history);
    // Documento novo ganha o historico agora (lazy): aplica os limites das preferencias.
    ApplyHistoryLimits(*docs_[index].history);
    layer_panel_widget_->SetCanvas(canvas_);
    layer_panel_widget_->SetHistoryManager(&canvas_widget_->History());
    history_panel_widget_->ScheduleRefresh();
    navigator_widget_->SetCanvas(canvas_);
    canvas_widget_->RecompositeAll();
    layer_panel_widget_->RefreshList();
    navigator_widget_->UpdateThumbnail(canvas_widget_->CompositeImage());

    if (status_dim_label_) {
        status_dim_label_->setText(QString("%1 × %2 px").arg(canvas_->Width()).arg(canvas_->Height()));
    }
    Draw::WindowLayoutBuilder::UpdateMemoryStatus(*this);
    UpdateDocTitle(index);
    UpdateEmptyDocumentState();
}

void StartMain::OnTabCloseRequested(int index) {
    if (canvas_widget_) {
        Draw::CanvasStrokeHandler::SettleAllStrokes(*canvas_widget_);   // fechar leva o traço inteiro
    }
    if (index < 0 || index >= static_cast<int>(docs_.size())) {
        return;
    }

    if (!Draw::DocumentController::PromptSaveIfModified(*this, index)) {
        return;
    }

    autosave_manager_.OnDocumentClosed(docs_[index].autosave_key);
    const std::shared_ptr<Draw::Canvas> closed_canvas = docs_[index].canvas;
    const int active_before = doc_tabs_->currentIndex();
    Draw::FloatingCanvasController::ForgetDocument(*this, index);

    if (docs_.size() <= 1) {
        docs_[0].canvas = std::make_shared<Draw::Canvas>(
            Draw::WindowLayoutBuilder::kDefaultCanvasWidth,
            Draw::WindowLayoutBuilder::kDefaultCanvasHeight,
            Draw::WindowLayoutBuilder::kDefaultCanvasDpi);
        docs_[0].canvas->SetModified(false);
        docs_[0].title = Draw::UntitledTitle(1);
        docs_[0].file_path = "";
        docs_[0].is_modified = false;
        docs_[0].history = std::make_shared<Draw::HistoryManager>();
        OnTabChanged(0);
        UpdateDocTitle(0);
        emit documentTabClosed(closed_canvas);
        return;
    }

    docs_.erase(docs_.begin() + index);

    doc_tabs_->blockSignals(true);
    doc_tabs_->removeTab(index);

    const int next_idx = Draw::FloatingCanvasController::PickIndexAfterClose(*this, index, active_before);
    doc_tabs_->setCurrentIndex(next_idx);
    doc_tabs_->blockSignals(false);

    OnTabChanged(next_idx);
    emit documentTabClosed(closed_canvas);
}

void StartMain::UpdateDocTitle(int index) {
    if (index < 0 || index >= static_cast<int>(docs_.size())) {
        return;
    }
    const auto& doc = docs_[index];
    bool is_mod = doc.is_modified || (doc.canvas && doc.canvas->IsModified());
    QString name = (is_mod ? "* " : "") + doc.title;
    if (doc_tabs_ && index < doc_tabs_->count()) {
        doc_tabs_->setTabText(index, name);
    }
    if (doc_tabs_ && doc_tabs_->currentIndex() == index) {
        setWindowTitle("DRAW - " + name);
    }
    if (doc.floating_host) {
        doc.floating_host->SetDocumentTitle(name);
    }
    SyncReferenceDesk();
}

void StartMain::MarkDocumentModified(int index) {
    int idx = (index >= 0) ? index : (doc_tabs_ ? doc_tabs_->currentIndex() : 0);
    if (idx >= 0 && idx < static_cast<int>(docs_.size())) {
        docs_[idx].is_modified = true;
        if (docs_[idx].canvas) {
            docs_[idx].canvas->SetModified(true);
        }
        UpdateDocTitle(idx);
    }
}

void StartMain::OnDocumentModified() {
    MarkDocumentModified();
    Draw::WindowLayoutBuilder::UpdateMemoryStatus(*this);
    history_panel_widget_->ScheduleRefresh();
    CheckMemory();
}

void StartMain::RunAutosave() {
    // Só com o canvas parado: no meio de um traço (ou de uma pincelada ainda sendo calculada) o
    // documento está pela metade. Tenta de novo logo depois.
    if (canvas_widget_ && Draw::CanvasStrokeHandler::StrokeBusy(*canvas_widget_)) {
        QTimer::singleShot(kAutosaveRetryMs, this, &StartMain::RunAutosave);
        return;
    }
    std::vector<int> dirty_docs;
    for (int i = 0; i < static_cast<int>(docs_.size()); ++i) {
        const auto& doc = docs_[i];
        const bool is_dirty = doc.canvas && (doc.is_modified || doc.canvas->IsModified());
        // Sujo mas igual ao último snapshot: nada a regravar (evita a cópia do documento a cada
        // tique com o app parado).
        if (is_dirty && autosave_manager_.HasChangedSinceSnapshot(doc.autosave_key, *doc.canvas)) {
            dirty_docs.push_back(i);
        }
    }
    if (dirty_docs.empty() || !canvas_widget_) {
        return;
    }

    canvas_widget_->ShowBusyOverlay(Draw::UiText::tr("Salvando automaticamente..."));
    // repaint() garante que a notificacao apareca mesmo se um worker terminar antes do primeiro
    // ciclo de paint (canvas pequeno). Desenha so este widget, sem abrir o event loop.
    if (Draw::CanvasBusyOverlay* overlay = canvas_widget_->BusyOverlay()) {
        overlay->repaint();
    }

    int scheduled = 0;
    for (int i : dirty_docs) {
        const auto& doc = docs_[i];
        if (autosave_manager_.SaveSnapshot(doc.autosave_key, doc.title, doc.file_path, *doc.canvas)) {
            ++scheduled;
        }
    }
    // O overlay fica ate o ultimo worker: AllSnapshotsFinished (conectado no construtor) o esconde.
    // Se nada foi escalonado E nao ha trabalho anterior em voo, esconde aqui.
    if (scheduled == 0 && autosave_manager_.PendingSnapshots() == 0) {
        canvas_widget_->HideBusyOverlay();
    }
}

void StartMain::OnNewFile() {
    Draw::DocumentController::NewFile(*this);
}

void StartMain::OnOpenFile() {
    Draw::DocumentController::OpenFile(*this);
}

void StartMain::OnResizeCanvas() {
    Draw::DocumentController::ResizeCanvas(*this);
}

void StartMain::OnImportImage() {
    Draw::DocumentController::ImportImage(*this);
}

void StartMain::OnSaveFile() {
    Draw::DocumentController::SaveFile(*this);
}

void StartMain::OnSaveFileAs() {
    Draw::DocumentController::SaveFileAs(*this);
}

void StartMain::OnExportImage() {
    Draw::DocumentController::ExportImage(*this);
}

void StartMain::OnCloseActiveTab() {
    Draw::DocumentController::CloseActiveTab(*this);
}

// F9: a tela inicial escolhida nas Preferências. "Nada" não agenda nada (a janela fica sem
// documento); "Novo canvas" e "Último trabalho" rodam depois que a janela aparece, e se o
// diálogo for cancelado ou o arquivo não abrir, o canvas padrão entra no lugar.
void StartMain::RunStartupDocumentAction() {
    if (!docs_.empty()) {
        return;   // o DRAW foi aberto com um arquivo (duplo clique): é ele que a pessoa quer ver
    }
    const Draw::StartupOpenMode mode = settings_store_.Settings().startup.open;
    if (mode == Draw::StartupOpenMode::NewCanvasDialog) {
        Draw::DocumentController::NewFile(*this);
        if (docs_.empty()) {
            Draw::DocumentController::OpenDefaultCanvas(*this);
        }
        return;
    }
    if (mode == Draw::StartupOpenMode::LastWork) {
        const QString path = LastWorkPath(settings_store_.Settings().recent_files.paths);
        if (!path.isEmpty() && Draw::DocumentController::OpenFilePath(*this, path)) {
            return;
        }
        LOG_WARN("App", "Último trabalho não encontrado ou ilegível: {}", path.toStdString());
        if (docs_.empty()) {
            Draw::DocumentController::OpenDefaultCanvas(*this);
        }
    }
}

void StartMain::CheckRecoverySession() {
    Draw::DocumentController::CheckRecoverySession(*this);
}
