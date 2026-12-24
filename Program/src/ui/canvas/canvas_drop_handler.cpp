#include "canvas_drop_handler.hpp"
#include "floating_canvas_host.hpp"
#include "canvas_widget.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include "../main_window/startmain.h"
#include "../document/document_controller.hpp"
#include "../common/ui_text.hpp"
#include <QFileInfo>
#include <QUrl>
#include <QMenu>
#include <QAction>
#include <QCursor>
#include <cmath>

namespace Draw {

bool CanvasDropHandler::IsProjectFile(const QString& path) {
    QString p = path.toLower();
    if (p.endsWith(".draw") || p.endsWith(".sai") || p.endsWith(".sai2")) {
        return true;
    }
    return false;
}

bool CanvasDropHandler::IsImageFile(const QString& path) {
    QString p = path.toLower();
    if (p.endsWith(".png") || p.endsWith(".jpg") || p.endsWith(".jpeg") ||
        p.endsWith(".bmp") || p.endsWith(".webp") || p.endsWith(".tif") ||
        p.endsWith(".tiff") || p.endsWith(".ico") || p.endsWith(".ppm")) {
        return true;
    }
    return false;
}

bool CanvasDropHandler::IsSupportedFile(const QString& path) {
    if (IsProjectFile(path) || IsImageFile(path)) {
        return true;
    }
    return false;
}

bool CanvasDropHandler::CanAccept(const QMimeData* mime_data) {
    if (!mime_data || !mime_data->hasUrls()) {
        return false;
    }
    const auto urls = mime_data->urls();
    for (const QUrl& url : urls) {
        if (url.isLocalFile() && IsSupportedFile(url.toLocalFile())) {
            return true;
        }
    }
    return false;
}

void CanvasDropHandler::HandleDragEnter(CanvasWidget& widget, QDragEnterEvent* event) {
    if (CanAccept(event->mimeData())) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void CanvasDropHandler::HandleDragMove(CanvasWidget& widget, QDragMoveEvent* event) {
    if (CanAccept(event->mimeData())) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void CanvasDropHandler::HandleDrop(CanvasWidget& widget, QDropEvent* event) {
    if (!CanAccept(event->mimeData())) {
        event->ignore();
        return;
    }

    // F11: o canvas pode estar numa janela flutuante; a dona continua sendo a StartMain.
    StartMain* window = FloatingCanvasHost::OwnerOf(&widget);
    if (!window) {
        event->ignore();
        return;
    }

    QStringList project_files;
    QStringList image_files;
    const auto urls = event->mimeData()->urls();
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) {
            continue;
        }
        QString p = url.toLocalFile();
        if (IsProjectFile(p)) {
            project_files.append(p);
        } else if (IsImageFile(p)) {
            image_files.append(p);
        }
    }

    if (project_files.isEmpty() && image_files.isEmpty()) {
        event->ignore();
        return;
    }

    event->acceptProposedAction();

    for (const QString& proj : project_files) {
        DocumentController::OpenFilePath(*window, proj);
    }

    if (image_files.isEmpty()) {
        return;
    }

    QPoint screen_drop_pt = event->position().toPoint();
    Vec2 c_pos = widget.MapScreenToCanvas(screen_drop_pt);
    QPoint drop_canvas_pt(static_cast<int>(std::round(c_pos.x)), static_cast<int>(std::round(c_pos.y)));

    if (!window->ActiveCanvas() || window->docs_.empty()) {
        for (const QString& img : image_files) {
            DocumentController::OpenFilePath(*window, img);
        }
        return;
    }

    if (event->modifiers() & Qt::ControlModifier) {
        for (const QString& img : image_files) {
            DocumentController::OpenFilePath(*window, img);
        }
        return;
    }

    if (event->modifiers() & Qt::ShiftModifier) {
        for (const QString& img : image_files) {
            DocumentController::ImportImageAsLayer(*window, img, &drop_canvas_pt);
        }
        return;
    }

    QMenu menu(&widget);
    menu.setStyleSheet(ThemeProject::WorkspaceWidgetsTheme::CanvasDropMenuStyle());

    QString import_text = (image_files.size() > 1)
        ? UiText::tr("Importar %1 Imagens como Novas Camadas").arg(image_files.size())
        : UiText::tr("Importar como Nova Camada");
    QString open_text = (image_files.size() > 1)
        ? UiText::tr("Abrir %1 Imagens em Novas Abas").arg(image_files.size())
        : UiText::tr("Abrir como Novo Documento");

    QAction* act_import = menu.addAction(import_text);
    QAction* act_open = menu.addAction(open_text);
    menu.addSeparator();
    menu.addAction(UiText::tr("Cancelar"));

    QAction* chosen = menu.exec(QCursor::pos());
    if (chosen == act_import) {
        for (const QString& img : image_files) {
            DocumentController::ImportImageAsLayer(*window, img, &drop_canvas_pt);
        }
    } else if (chosen == act_open) {
        for (const QString& img : image_files) {
            DocumentController::OpenFilePath(*window, img);
        }
    }
}

void CanvasDropHandler::HandleDropOutside(StartMain& window, QDropEvent* event) {
    if (!CanAccept(event->mimeData())) {
        event->ignore();
        return;
    }

    event->acceptProposedAction();
    const auto urls = event->mimeData()->urls();
    for (const QUrl& url : urls) {
        if (url.isLocalFile()) {
            QString p = url.toLocalFile();
            if (IsSupportedFile(p)) {
                DocumentController::OpenFilePath(window, p);
            }
        }
    }
}

} // namespace Draw
