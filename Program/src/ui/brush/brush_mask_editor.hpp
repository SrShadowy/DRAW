#pragma once

#include "../../core/base/types.hpp"
#include <QWidget>
#include <cstdint>
#include <vector>

namespace Draw {

// F21d — desenho da máscara 8 bits de uma ponta ou textura (255 = tinta cheia, 0 = vazio). Mostra
// tinta preta sobre papel branco. Com `tiled` (textura), mostra 2×2 cópias e a pincelada dá a volta
// nas bordas, para a repetição não ter costura. A caneta modula a opacidade pela pressão.
class BrushMaskEditor : public QWidget {
    Q_OBJECT

public:
    explicit BrushMaskEditor(QWidget* parent = nullptr);

    void SetTiled(bool tiled);
    // Máscara nova (w×h); vetor menor que w×h é recusado.
    void SetMask(int width, int height, std::vector<uint8_t> mask);
    void ClearMask();   // sem máscara nenhuma (HasMask() falso)
    void Fill(uint8_t value);
    void Invert();
    void SetBrush(double radius_px, int opacity_percent, bool erase, bool mirror);

    [[nodiscard]] bool HasMask() const noexcept { return width_ > 0 && height_ > 0; }
    [[nodiscard]] int MaskWidth() const noexcept { return width_; }
    [[nodiscard]] int MaskHeight() const noexcept { return height_; }
    [[nodiscard]] const std::vector<uint8_t>& Mask() const noexcept { return mask_; }

    // Pincelada de `from` a `to` em coordenadas da máscara (usada pelo mouse e pelos testes).
    void PaintSegment(Vec2 from, Vec2 to, double pressure);

signals:
    void maskChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void tabletEvent(QTabletEvent* event) override;

private:
    void StampAt(Vec2 center, double pressure);
    void StampOnce(Vec2 center, double alpha);
    [[nodiscard]] QRectF ViewRect() const;
    [[nodiscard]] Vec2 ToMask(QPointF widget_pos) const;
    void PointerDown(QPointF pos, double pressure);
    void PointerMove(QPointF pos, double pressure);
    void PointerUp();
    void RebuildImage();

    int width_ = 0;
    int height_ = 0;
    std::vector<uint8_t> mask_;
    QImage image_;   // papel branco + tinta preta (cinza = 255 − máscara)
    bool tiled_ = false;
    double radius_px_ = 8;
    double opacity_ = 1;
    bool erase_ = false;
    bool mirror_ = false;
    bool drawing_ = false;
    Vec2 last_{0, 0};
};

} // namespace Draw
