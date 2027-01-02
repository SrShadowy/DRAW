#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QWidget>
#include <vector>

namespace Draw {

inline constexpr int kBrushIconSidePx = 128;
inline constexpr int kBrushIconDefaultPenPx = 12;

// F34 — onde se desenha o ícone do pincel: uma folha quadrada e transparente, mostrada ampliada.
class BrushIconPad : public QWidget {
    Q_OBJECT

public:
    explicit BrushIconPad(QWidget* parent = nullptr);

    // Começa de uma imagem (ajustada à folha) ou, com a nula, de uma folha vazia. Esquece o desfazer.
    void SetImage(const QImage& image);
    [[nodiscard]] const QImage& Image() const noexcept { return sheet_; }
    [[nodiscard]] bool IsBlank() const;
    [[nodiscard]] bool CanUndo() const noexcept { return !before_.empty(); }

    void SetInk(const QColor& ink) { ink_ = ink; }
    void SetPenWidth(int width_px) { pen_width_ = width_px; }
    void SetErasing(bool erasing) { erasing_ = erasing; }
    void Undo();
    void Clear();

signals:
    void imageChanged();   // fim de um traço, desfazer, limpar ou imagem nova

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    [[nodiscard]] QRectF SheetRect() const;
    [[nodiscard]] QPointF ToSheet(QPointF widget_pos) const;
    void StrokeTo(QPointF sheet_pos);
    void RememberForUndo();

    QImage sheet_;
    std::vector<QImage> before_;   // a folha antes de cada passo
    QColor ink_;
    QPointF last_;
    int pen_width_ = kBrushIconDefaultPenPx;
    bool erasing_ = false;
    bool drawing_ = false;
};

} // namespace Draw
