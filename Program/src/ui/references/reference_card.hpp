#pragma once

#include "../dialogs/reference_grips.hpp"
#include "desk_pointer.hpp"
#include <optional>

namespace Draw {

class ReferenceDesk;

// Uma referência solta na mesa, como aparece na tela agora. Só ocupa (e só recebe cliques em) a própria
// imagem e os puxadores; quem decide o que fazer é a ReferenceDesk.
class ReferenceCard : public DeskPointer {
public:
    ReferenceCard(QWidget* canvas, ReferenceDesk& desk, size_t index);

    // `item` já em coordenadas do canvas na tela.
    void Put(const ReferenceItem& item, bool selected);
    void SetIndex(size_t index) noexcept { index_ = index; }
    void SetDot(const std::optional<QPointF>& uv);      // onde a caneta está no desenho
    void SetTones(bool on) noexcept { tones_ = on; }    // vale na próxima pintura
    void SetCrop(const QRectF& uv);                     // recorte sendo arrastado
    [[nodiscard]] const ReferenceItem& Item() const noexcept { return item_; }
    [[nodiscard]] const std::optional<QPointF>& Dot() const noexcept { return dot_; }
    [[nodiscard]] ReferenceGrips Grips() const;

protected:
    bool Press(const QPointF& global, Qt::KeyboardModifiers modifiers) override;
    void Move(const QPointF& global, Qt::KeyboardModifiers modifiers) override;
    void Release(const QPointF& global) override;
    void DoubleClick(const QPointF& global) override;
    void Hover(const QPointF& global) override;
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    bool event(QEvent* event) override;

private:
    ReferenceDesk& desk_;
    size_t index_;
    ReferenceItem item_;
    bool selected_ = false;
    bool tones_ = false;
    std::optional<QPointF> dot_;
    QRectF crop_;
};

// Bolinha do ponto gêmeo, na referência e no desenho, cheia com a cor que a referência tem ali.
void PaintTwinDot(QPainter& painter, const QPointF& at, const QColor& color);
inline constexpr double kTwinDotPx = 12;

} // namespace Draw
