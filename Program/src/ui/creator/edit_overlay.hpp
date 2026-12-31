#pragma once

// A película por cima do DRAW no modo de edição: mostra as zonas, escolhe e recebe peças. Enquanto
// ela está ali, nada do que está embaixo recebe clique.

#include "creator_model.hpp"
#include <QWidget>
#include <array>

namespace Draw::Zones {
class LiveShell;
}

namespace Draw::Creator {

inline constexpr char kPieceMime[] = "application/x-draw-peca";

// Arrasta uma peça; devolve false se ela foi solta fora de tudo.
bool DragPiece(QWidget* source, const QString& id);

class EditOverlay : public QWidget {
    Q_OBJECT

public:
    EditOverlay(Model& model, QWidget& draw, Draw::Zones::LiveShell& shell, QWidget* parent);

    // A foto do DRAW; esta película mostra e marca por cima dela.
    void SetPicture(const QPixmap& picture);
    // Das medidas do DRAW para as da foto na tela.
    [[nodiscard]] QRect ToView(const QRect& in_shell) const;
    [[nodiscard]] QPoint ToView(const QPoint& in_shell) const { return ToView(QRect(in_shell, QSize(1, 1))).topLeft(); }

    struct Target {
        bool valid = false;
        ZoneId zone = ZoneId::Top1;
        int at = -1;
    };
    [[nodiscard]] Target TargetAt(const QPoint& pos) const;
    [[nodiscard]] QString PieceAt(const QPoint& pos) const;
    // As zonas desligadas ganham um lugar tracejado enquanto algo está sendo arrastado.
    [[nodiscard]] QRect SlotRect(ZoneId id) const { return slots_[static_cast<size_t>(id)]; }
    void SetDragging(bool on);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void PlaceSlots();
    [[nodiscard]] double Scale() const;
    [[nodiscard]] QPoint ToShell(const QPoint& in_view) const;
    [[nodiscard]] QRect AreaOf(ZoneId id) const;
    void PaintTag(QPainter& painter, const QPoint& center, const QString& text) const;
    void PaintInsertion(QPainter& painter) const;
    void PaintSelection(QPainter& painter) const;

    Model& model_;
    QWidget& draw_;
    Draw::Zones::LiveShell& shell_;
    QPixmap picture_;
    QPixmap scaled_;
    std::array<QRect, Draw::Zones::kZoneCount> slots_{};
    Target target_;
    bool dragging_ = false;
    QPoint pressed_at_;
    QString pressed_piece_;
};

} // namespace Draw::Creator
