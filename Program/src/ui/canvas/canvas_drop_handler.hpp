#pragma once

#include <QMimeData>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QString>

class StartMain;

namespace Draw {

class CanvasWidget;

class CanvasDropHandler {
public:
    static bool CanAccept(const QMimeData* mime_data);
    static bool IsSupportedFile(const QString& path);
    static bool IsProjectFile(const QString& path);
    static bool IsImageFile(const QString& path);

    static void HandleDragEnter(CanvasWidget& widget, QDragEnterEvent* event);
    static void HandleDragMove(CanvasWidget& widget, QDragMoveEvent* event);
    static void HandleDrop(CanvasWidget& widget, QDropEvent* event);
    static void HandleDropOutside(StartMain& window, QDropEvent* event);
};

} // namespace Draw
