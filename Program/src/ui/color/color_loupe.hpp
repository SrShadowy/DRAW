#pragma once

#include "../../core/base/types.hpp"
#include <QWidget>

namespace Draw {

// F43e — lupa da roda de cores: enquanto a pessoa arrasta, mostra acima da mão a cor nova ao lado da
// que estava, com o código. É filha da JANELA (não da roda) para poder passar da borda do painel, e
// não uma janela própria: no Wayland uma janelinha não pode andar atrás da caneta.
class ColorLoupe : public QWidget {
    Q_OBJECT

public:
    ColorLoupe();

    // Mostra (ou move) a lupa para o ponto `at` de `source`.
    void ShowFor(QWidget& source, const QPointF& at, Color32 before, Color32 now);
    [[nodiscard]] Color32 Before() const noexcept { return before_; }
    [[nodiscard]] Color32 Now() const noexcept { return now_; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Color32 before_{};
    Color32 now_{};
};

// "#RRGGBB", como na caixa hexadecimal da roda.
[[nodiscard]] QString ColorHexText(Color32 color);

} // namespace Draw
