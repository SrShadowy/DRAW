#pragma once

#include "../../tools/sheet_guides.hpp"
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <array>
#include <optional>

class QWidget;

namespace Draw {

class CanvasWidget;
class CanvasRulerStrip;

inline constexpr int kRulerThicknessPx = 18;

// F41h — réguas em cima e à esquerda do canvas. São irmãs dele, dentro de quem o hospeda (janela
// principal ou canvas destacado): o canvas encolhe para dar lugar, então elas não cobrem a folha nem são
// repintadas pelo traço. Puxar da régua cria uma linha-guia.
class CanvasRulers : public QObject {
    Q_OBJECT

public:
    explicit CanvasRulers(CanvasWidget& canvas);
    ~CanvasRulers() override;

    void SetShown(bool on);
    [[nodiscard]] bool IsShown() const noexcept { return shown_; }
    // Faixa de cima (Horizontal) ou da esquerda (Vertical).
    [[nodiscard]] QWidget* Strip(Qt::Orientation side) const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void FollowHost();    // muda de janela com o canvas
    void PlaceStrips();
    void Repaint();
    void SetHostMargins(int thickness);
    void PointerAt(std::optional<QPointF> view_pos);

    CanvasWidget& canvas_;
    QPointer<QWidget> host_;
    std::array<QPointer<CanvasRulerStrip>, 2> strips_;
    bool shown_ = false;
};

// Graduação de uma borda da vista: a posição no canvas cresce em linha reta ao longo dela, em qualquer
// giro. Mostra o eixo que mais anda ali.
struct RulerScale {
    bool shows_x = true;
    double start = 0;     // valor no começo da borda
    double per_px = 1;    // quanto anda por px de tela
};
[[nodiscard]] RulerScale RulerScaleOf(const CanvasWidget& canvas, Qt::Orientation side);
// Distância entre números, em px do canvas: 1, 2 ou 5 vezes uma potência de dez.
[[nodiscard]] double RulerLabelStep(double canvas_px_per_screen_px) noexcept;

} // namespace Draw
