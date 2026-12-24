#pragma once

#include "../../brush/brush_params.hpp"
#include "../../core/base/types.hpp"
#include <QImage>
#include <QString>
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

    // Metade do tamanho (paleta de pincéis): desenhar custa cerca de um quarto. Chamar antes de mostrar.
    void SetCompact();
    void SetCaption(const QString& caption);     // no lugar de "Tamanho N px"
    void SetParams(const BrushParams& params);   // refaz depois da espera
    void SetInkColor(Color32 color);
    void RenderNow();                            // refaz já (testes e primeira exibição)

    [[nodiscard]] const QImage& DabImage() const noexcept { return dab_; }
    [[nodiscard]] const QImage& StripImage() const noexcept { return strip_; }
    [[nodiscard]] double ShownSize() const noexcept { return shown_size_; }

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    [[nodiscard]] int StripWidth() const noexcept { return kStripWidth / reduction_; }
    [[nodiscard]] int StripHeight() const noexcept { return kStripHeight / reduction_; }
    [[nodiscard]] int DabSide() const noexcept { return kDabSide / reduction_; }

    int reduction_ = 1;
    bool stale_ = false;   // mudou enquanto estava escondida: desenha ao aparecer
    QString caption_;
    BrushParams params_;
    Color32 ink_{20, 20, 20, 255};
    QImage dab_;
    QImage strip_;
    double shown_size_ = 0;
    QTimer debounce_;
};

} // namespace Draw
