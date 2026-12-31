#pragma once

#include <QIcon>
#include <QPixmap>
#include <QColor>

namespace Draw {

class UiIcons {
public:
    static QIcon Eye(bool visible, int size = 16);
    static QIcon Folder(bool open, int size = 16);
    static QIcon Chevron(bool expanded, int size = 12);
    static QIcon Clipping(bool active, int size = 14);
    static QIcon NewLayer(int size = 16);
    static QIcon NewFolder(int size = 16);
    static QIcon NewLineworkLayer(int size = 16);   // ui_icons_linework.cpp
    static QIcon GroupToggle(int size = 16);
    static QIcon ArrowUp(int size = 16);
    static QIcon ArrowDown(int size = 16);
    static QIcon MergeDown(int size = 16);
    static QIcon Trash(int size = 16);
    static QIcon BrushNib(int size = 14);
    static QIcon PenNib(int size = 14);
    static QIcon FolderArrow(bool expanded, int size = 14);

    // ui_icons_glyphs.cpp — no lugar de caracteres de fonte ("⇄", "⧉", "▲").
    static QIcon Swap(int size = 16);
    static QIcon Detach(int size = 16);
    static QIcon Close(int size = 16);
    static QIcon Triangle(Qt::ArrowType direction, int size = 12);
    // Espelhar (Horizontal troca a esquerda com a direita) e girar 90°, para o menu do canvas.
    static QIcon Flip(Qt::Orientation orientation, const QColor& color, int size = 16);
    static QIcon QuarterTurn(bool clockwise, const QColor& color, int size = 16);
    // Situação de uma sala, na cor do texto ao lado.
    static QIcon Check(const QColor& color, int size = 16);
    static QIcon Lock(const QColor& color, int size = 16);
    static QIcon LockOpen(const QColor& color, int size = 16);
    static QIcon Blocked(const QColor& color, int size = 16);
};

} // namespace Draw
