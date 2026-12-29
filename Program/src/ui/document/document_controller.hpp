#pragma once

#include <QString>
#include <QPoint>
#include "../../core/canvas/canvas.hpp"
#include <memory>

class StartMain;

namespace Draw {

class Canvas;

class DocumentController {
public:
    static void NewFile(StartMain& window);
    static void OpenFile(StartMain& window);
    static bool OpenFilePath(StartMain& window, const QString& path);
    // Abre um canvas ja carregado como aba (arquivo aberto, documento recebido do Draw Coop).
    // `path` vazio = documento sem arquivo.
    static void OpenCanvasAsDocument(StartMain& window, std::shared_ptr<Canvas> canvas,
                                     const QString& title, const QString& path = QString());
    // Abre o canvas em branco do tamanho padrão (o de sempre).
    static void OpenDefaultCanvas(StartMain& window);
    static void ImportImage(StartMain& window);
    // F44: muda o tamanho do canvas atual (sem abrir documento novo).
    static void ResizeCanvas(StartMain& window);
    // F51: gira ou espelha o documento atual (Imagem → Girar/Espelhar).
    static void ReorientCanvas(StartMain& window, CanvasOrientation op);
    static bool ImportImageAsLayer(StartMain& window, const QString& path, const QPoint* drop_canvas_pos = nullptr);
    static bool SaveFile(StartMain& window, int doc_index = -1);
    static bool SaveFileAs(StartMain& window, int doc_index = -1);
    static void ExportImage(StartMain& window);
    static void CloseActiveTab(StartMain& window);
    static bool PromptSaveIfModified(StartMain& window, int doc_index);
    static bool PromptSaveAllModified(StartMain& window);
    static void CheckRecoverySession(StartMain& window);
};

} // namespace Draw
