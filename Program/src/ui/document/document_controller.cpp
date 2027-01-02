#include "document_controller.hpp"
#include "../canvas/canvas_stroke_handler.hpp"
#include "../main_window/startmain.h"
#include "../workspace/window_layout_builder.hpp"
#include "../dialogs/new_canvas_dialog.hpp"
#include "../canvas/floating_canvas_controller.hpp"
#include "../../core/base/logger.hpp"
#include "save_format_warnings.hpp"
#include "open_warnings.hpp"
#include "untitled_title.hpp"
#include "../common/ui_text.hpp"
#include <QFileDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QFileInfo>
#include <QPointer>
#include <QTimer>

namespace Draw {

void DocumentController::NewFile(StartMain& window) {
    NewCanvasDialog dlg(&window);
    dlg.SetMarginTemplates(window.settings_store_.Settings().sheet_guides.templates);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    int w = dlg.CanvasWidth();
    int h = dlg.CanvasHeight();
    LOG_INFO("UI", "Criando novo canvas: {}x{} px @ {:.1f} DPI", w, h, dlg.CanvasDpi());
    auto new_can = std::make_shared<Canvas>(w, h, dlg.CanvasDpi());
    auto bg = dlg.BackgroundColor();
    new_can->SetPaperColor(Color32(bg.red(), bg.green(), bg.blue(), bg.alpha()));
    new_can->SetModified(false);

    QString title = UntitledTitle(window.docs_.size() + 1);
    window.docs_.push_back({new_can, title, "", false});

    int new_idx = window.doc_tabs_->addTab(title);
    window.doc_tabs_->setCurrentIndex(new_idx);
    window.UpdateDocTitle(new_idx);
    if (!dlg.Margins().Empty()) {   // F41i
        CanvasSheetGuideHandler::SetMargins(*window.canvas_widget_, dlg.Margins());
    }
}

void DocumentController::OpenFile(StartMain& window) {
    QString filter = UiText::tr("Todos os Formatos Suportados (*.draw *.sai *.sai2 *.psd *.psb *.kra *.png *.jpg *.jpeg *.bmp *.webp);;"
                     "DRAW Nativo (*.draw);;"
                     "Adobe Photoshop (*.psd *.psb);;"
                     "Krita (*.kra);;"
                     "Paint Tool SAI 2 (*.sai2);;"
                     "Paint Tool SAI 1 (*.sai);;"
                     "Imagens Raster (*.png *.jpg *.jpeg *.bmp *.webp);;"
                     "Todos os Arquivos (*.*)");

    QString path = QFileDialog::getOpenFileName(&window, UiText::tr("Abrir Arquivo"), "", filter);
    if (path.isEmpty()) {
        return;
    }
    OpenFilePath(window, path);
}

void DocumentController::OpenCanvasAsDocument(StartMain& window, std::shared_ptr<Canvas> canvas,
                                              const QString& title, const QString& path) {
    canvas->SetModified(false);
    LOG_INFO("UI", "Documento '{}' exibido na interface", title.toStdString());

    // Uma aba "Sem titulo" vazia e intocada e substituida em vez de ficar sobrando.
    if (window.docs_.size() == 1 && window.docs_[0].file_path.isEmpty() &&
        !window.docs_[0].is_modified && window.docs_[0].canvas && !window.docs_[0].canvas->IsModified() &&
        IsUntitledTitle(window.docs_[0].title)) {
        FloatingCanvasController::ForgetDocument(window, 0);   // F11b: nao orfanar a janela dela
        window.docs_[0] = {canvas, title, path, false};
        window.OnTabChanged(0);
        window.UpdateDocTitle(0);
        return;
    }

    window.docs_.push_back({canvas, title, path, false});
    int new_idx = window.doc_tabs_->addTab(title);
    window.doc_tabs_->setCurrentIndex(new_idx);
    window.UpdateDocTitle(new_idx);
}

void DocumentController::OpenDefaultCanvas(StartMain& window) {
    auto canvas = std::make_shared<Canvas>(
        WindowLayoutBuilder::kDefaultCanvasWidth,
        WindowLayoutBuilder::kDefaultCanvasHeight,
        WindowLayoutBuilder::kDefaultCanvasDpi);
    canvas->SetModified(false);
    OpenCanvasAsDocument(window, canvas, UntitledTitle(static_cast<int>(window.docs_.size()) + 1), "");
}

bool DocumentController::OpenFilePath(StartMain& window, const QString& path) {
    if (path.isEmpty()) {
        return false;
    }

    auto new_can = std::make_shared<Canvas>(1920, 1080, 300.0);
    DrawLoadReport load_report;
    if (IsOk(window.file_manager_.OpenDocument(path.toStdString(), *new_can, &load_report))) {
        WarnAboutOpenedFile(window, path, load_report);
        OpenCanvasAsDocument(window, new_can, QFileInfo(path).fileName(), path);
        window.settings_store_.AddRecentFile(path);   // F50
        return true;
    }

    LOG_ERROR("UI", "Falha ao abrir ou decodificar arquivo '{}'", path.toStdString());
    QMessageBox::critical(&window, UiText::tr("Erro ao Abrir"), UiText::tr("Não foi possível decodificar o arquivo:\n") + path);
    return false;
}

void DocumentController::ImportImage(StartMain& window) {
    QString filter = UiText::tr("Imagens Raster (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff);;Todos (*.*)");
    QString path = QFileDialog::getOpenFileName(&window, UiText::tr("Importar Imagem como Nova Camada"), "", filter);
    if (path.isEmpty()) {
        return;
    }
    ImportImageAsLayer(window, path, nullptr);
}

bool DocumentController::ImportImageAsLayer(StartMain& window, const QString& path, const QPoint* drop_canvas_pos) {
    if (path.isEmpty()) {
        return false;
    }
    if (!window.canvas_) {
        return OpenFilePath(window, path);
    }
    QImage img(path);
    if (img.isNull()) {
        QMessageBox::warning(&window, UiText::tr("Importar Imagem"), UiText::tr("Não foi possível carregar a imagem:\n") + path);
        return false;
    }

    QImage conv = img.convertToFormat(QImage::Format_RGBA8888);
    int img_w = conv.width();
    int img_h = conv.height();

    int ox = 0;
    int oy = 0;
    if (drop_canvas_pos) {
        ox = drop_canvas_pos->x() - img_w / 2;
        oy = drop_canvas_pos->y() - img_h / 2;
    } else {
        ox = (window.canvas_->Width() - img_w) / 2;
        oy = (window.canvas_->Height() - img_h) / 2;
    }

    QString base_name = QFileInfo(path).fileName();
    auto layer = std::make_shared<Layer>(base_name.toStdString(), LayerType::Raster);

    for (int y = 0; y < img_h; ++y) {
        int cy = oy + y;
        const Color32* line = reinterpret_cast<const Color32*>(conv.constScanLine(y));
        for (int x = 0; x < img_w; ++x) {
            int cx = ox + x;
            if (line[x].a > 0) {
                layer->Grid().SetPixel(cx, cy, line[x]);
            }
        }
    }

    if (window.GetCanvasWidget() && window.GetCanvasWidget()->CoopInSession()) {
        window.GetCanvasWidget()->CoopPasteLayer(layer);
        return true;
    }

    layer->SetId(window.canvas_->NextLayerId());
    size_t insert_idx = window.canvas_->LayerCount();
    window.canvas_->InsertLayer(insert_idx, layer);
    window.canvas_->SetActiveLayerIndex(insert_idx);

    if (window.canvas_widget_) {
        window.canvas_widget_->StartPastedTransform(layer->Id());
    }
    if (window.layer_panel_widget_) {
        window.layer_panel_widget_->RefreshList();
    }
    if (window.navigator_widget_ && window.canvas_widget_) {
        window.navigator_widget_->UpdateThumbnail(window.canvas_widget_->GetThumbnailImage(180, 180));
    }
    window.MarkDocumentModified();
    window.settings_store_.AddRecentFile(path);   // F50
    return true;
}

bool DocumentController::SaveFile(StartMain& window, int doc_index) {
    if (window.docs_.empty()) {
        return false;
    }
    CanvasStrokeHandler::SettleAllStrokes(*window.GetCanvasWidget());   // o arquivo leva o traço inteiro
    int idx = (doc_index >= 0) ? doc_index : (window.doc_tabs_ ? window.doc_tabs_->currentIndex() : 0);
    if (idx < 0 || idx >= static_cast<int>(window.docs_.size())) {
        return false;
    }

    auto& doc = window.docs_[idx];
    if (doc.file_path.isEmpty() || IsUntitledTitle(doc.title)) {
        return SaveFileAs(window, idx);
    }
    // Aberto de um formato que o DRAW só lê (.kra, .sai, .webp): escolher onde salvar.
    if (!FileManager::CanSaveDocumentTo(doc.file_path.toStdString())) {
        return SaveFileAs(window, idx);
    }

    if (doc.canvas && !ConfirmFormatCompatibility(&window, doc.file_path, *doc.canvas)) {
        return false;
    }

    if (IsOk(window.file_manager_.SaveDocument(doc.file_path.toStdString(), *doc.canvas))) {
        doc.is_modified = false;
        if (doc.canvas) {
            doc.canvas->SetModified(false);
        }
        window.autosave_manager_.OnDocumentSaved(doc.autosave_key);
        window.UpdateDocTitle(idx);
        return true;
    }

    QMessageBox::warning(&window, UiText::tr("Erro ao Salvar"),
        UiText::tr("Não foi possível gravar em:\n%1\n\nO arquivo pode estar aberto em outro programa ou marcado "
                   "como somente leitura, ou o disco pode estar cheio. Escolha outro lugar para salvar.")
            .arg(doc.file_path));
    return SaveFileAs(window, idx);
}

bool DocumentController::SaveFileAs(StartMain& window, int doc_index) {
    if (window.docs_.empty()) {
        return false;
    }
    CanvasStrokeHandler::SettleAllStrokes(*window.GetCanvasWidget());   // o arquivo leva o traço inteiro
    int idx = (doc_index >= 0) ? doc_index : (window.doc_tabs_ ? window.doc_tabs_->currentIndex() : 0);
    if (idx < 0 || idx >= static_cast<int>(window.docs_.size())) {
        return false;
    }

    auto& doc = window.docs_[idx];
    QString base = doc.file_path.isEmpty() ? doc.title.section(' ', 0, 0) : QFileInfo(doc.file_path).baseName();
    QString def_name = QFileInfo(base).baseName() + ".draw";

    QString filter = UiText::tr("DRAW Canvas (*.draw);;Adobe Photoshop (*.psd);;Adobe Photoshop, documento grande (*.psb);;SAI 2 Canvas (*.sai2);;Todos (*.*)");
    QString path = QFileDialog::getSaveFileName(&window, UiText::tr("Salvar Como"), def_name, filter);
    if (path.isEmpty()) {
        return false;
    }

    if (doc.canvas && !ConfirmFormatCompatibility(&window, path, *doc.canvas)) {
        return false;
    }

    if (IsOk(window.file_manager_.SaveDocument(path.toStdString(), *doc.canvas))) {
        doc.file_path = path;
        doc.title = QFileInfo(path).fileName();
        doc.is_modified = false;
        if (doc.canvas) {
            doc.canvas->SetModified(false);
        }
        window.autosave_manager_.OnDocumentSaved(doc.autosave_key);
        window.UpdateDocTitle(idx);
        window.settings_store_.AddRecentFile(path);   // F50
        return true;
    }

    QMessageBox::critical(&window, UiText::tr("Erro ao Salvar"), UiText::tr("Falha ao gravar arquivo."));
    return false;
}

void DocumentController::CloseActiveTab(StartMain& window) {
    if (window.doc_tabs_) {
        window.OnTabCloseRequested(window.doc_tabs_->currentIndex());
    }
}

bool DocumentController::PromptSaveIfModified(StartMain& window, int doc_index) {
    if (doc_index < 0 || doc_index >= static_cast<int>(window.docs_.size())) {
        return true;
    }

    auto& doc = window.docs_[doc_index];
    bool is_mod = doc.is_modified || (doc.canvas && doc.canvas->IsModified());
    if (!is_mod) {
        return true;
    }

    if (window.doc_tabs_ && window.doc_tabs_->currentIndex() != doc_index) {
        window.doc_tabs_->setCurrentIndex(doc_index);
    }

    QString name = doc.title;
    if (name.isEmpty()) {
        name = UiText::tr("Sem título");
    }

    QMessageBox box(&window);
    box.setWindowTitle(UiText::tr("Salvar Alterações"));
    box.setText(UiText::tr("O documento \"%1\" foi alterado.\nDeseja salvar as alterações antes de fechar?").arg(name));
    box.setIcon(QMessageBox::Question);

    QPushButton* btn_save = box.addButton(UiText::tr("Salvar"), QMessageBox::AcceptRole);
    QPushButton* btn_discard = box.addButton(UiText::tr("Não Salvar"), QMessageBox::DestructiveRole);
    QPushButton* btn_cancel = box.addButton(UiText::tr("Cancelar"), QMessageBox::RejectRole);
    box.setDefaultButton(btn_save);

    box.exec();

    if (box.clickedButton() == btn_cancel) {
        return false;
    }
    if (box.clickedButton() == btn_save) {
        return SaveFile(window, doc_index);
    }
    if (box.clickedButton() == btn_discard) {
        return true;
    }
    return false;
}

bool DocumentController::PromptSaveAllModified(StartMain& window) {
    for (size_t i = 0; i < window.docs_.size(); ++i) {
        auto& doc = window.docs_[i];
        bool is_mod = doc.is_modified || (doc.canvas && doc.canvas->IsModified());
        if (is_mod) {
            if (!PromptSaveIfModified(window, static_cast<int>(i))) {
                return false;
            }
        }
    }
    return true;
}

void DocumentController::CheckRecoverySession(StartMain& window) {
    if (!window.autosave_manager_.HasUnrecoveredSession()) {
        return;
    }
    auto items = window.autosave_manager_.GetRecoveryDocuments();
    if (items.empty()) {
        return;
    }

    auto res = QMessageBox::question(&window, UiText::tr("Recuperação de Documentos"),
        UiText::tr("O DRAW detectou %1 documento(s) não salvo(s) de uma sessão anterior interrompida.\n\nDeseja recuperá-los agora?")
            .arg(items.size()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);

    if (res == QMessageBox::Yes) {
        for (const auto& item : items) {
            if (OpenFilePath(window, item.autosave_path)) {
                window.autosave_manager_.MarkRecovered(item);
                if (!window.docs_.empty()) {
                    auto& doc = window.docs_.back();
                    doc.title = UiText::tr("[Recuperado] ") + item.title;
                    doc.file_path = item.original_path;
                    doc.is_modified = true;
                    if (doc.canvas) {
                        doc.canvas->SetModified(true);
                    }
                    window.UpdateDocTitle(static_cast<int>(window.docs_.size()) - 1);
                }
            }
        }
    } else {
        window.autosave_manager_.DiscardRecovery();
    }
}

} // namespace Draw
