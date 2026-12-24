#pragma once

#include "../../core/base/types.hpp"
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QWidget>
#include <functional>

namespace Draw {

// Lupa do conta-gotas: um círculo ao lado da ponta com os pixels ampliados. O do meio é o que será
// escolhido; no anel, a cor nova fica em cima e a atual embaixo. Vale no canvas e nas referências.
// É filha da JANELA, como a ColorLoupe da roda: passa da borda da vista e anda atrás da caneta no Wayland.
class EyedropperLoupe : public QWidget {
    Q_OBJECT

public:
    static constexpr int kGridPixels = 11;   // ímpar: existe um pixel do meio

    struct Reading {
        QImage pixels;     // kGridPixels de lado, na orientação da tela; transparente = fora do desenho
        Color32 current;   // a cor em uso
        Color32 now;       // a cor sob a ponta
    };

    EyedropperLoupe();

    // Mostra (ou move) a lupa para o ponto `at` de `source`.
    void ShowFor(QWidget& source, const QPointF& at, Reading reading);
    [[nodiscard]] const Reading& Shown() const noexcept { return reading_; }

    // Lê a grade em volta de `at`. `right_of_at` e `below_at` são o ponto um pixel de tela à direita e
    // um abaixo, nas coordenadas do desenho (dão o giro e o espelho); `step` é o lado de um pixel nelas.
    [[nodiscard]] static QImage ReadGrid(const QPointF& at, const QPointF& right_of_at, const QPointF& below_at,
                                         double step, const std::function<QColor(const QPointF&)>& color_at);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void PaintPixels(QPainter& painter, const QRectF& lens) const;

    Reading reading_;
};

} // namespace Draw
