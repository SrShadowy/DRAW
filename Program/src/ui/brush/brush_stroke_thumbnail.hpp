#pragma once

#include "../../brush/brush_params.hpp"
#include "../../core/base/types.hpp"
#include <QImage>
#include <QTimer>
#include <QWidget>

namespace Draw {

// Editor de pincel, bloco 6 — miniatura ao lado dos parâmetros: o carimbo sozinho e uma fita de
// traço em S com a pressão subindo e descendo, desenhados pelo BrushEngine real e refeitos a cada
// ajuste (com uma espera curta, para arrastar um slider não refazer a cada pixel). O pincel é
// desenhado num tamanho que caiba; o tamanho de verdade aparece escrito.
class BrushStrokeThumbnail : public QWidget {
    Q_OBJECT

public:
    static constexpr int kStripWidth = 360;
    static constexpr int kStripHeight = 96;
    static constexpr int kDabSide = 96;

    explicit BrushStrokeThumbnail(QWidget* parent = nullptr);

    void SetParams(const BrushParams& params);   // refaz depois da espera
    void SetInkColor(Color32 color);
    void RenderNow();                            // refaz já (testes e primeira exibição)

    [[nodiscard]] const QImage& DabImage() const noexcept { return dab_; }
    [[nodiscard]] const QImage& StripImage() const noexcept { return strip_; }
    [[nodiscard]] double ShownSize() const noexcept { return shown_size_; }

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    BrushParams params_;
    Color32 ink_{20, 20, 20, 255};
    QImage dab_;
    QImage strip_;
    double shown_size_ = 0;
    QTimer debounce_;
};

} // namespace Draw
