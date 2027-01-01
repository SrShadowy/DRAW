#pragma once

#include "reference_item.hpp"
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <cmath>
#include <numbers>
#include <optional>
#include <vector>

namespace Draw {

// F60 — geometria do quadro de referências. É só apresentação: as imagens não são camadas, não
// entram no histórico e não são exportadas (I7). Coordenadas do quadro em px da imagem na escala 1;
// cada item tem centro, escala e giro próprios.

inline constexpr double kReferenceFullTurnDeg = 360;
inline constexpr double kReferenceHalfTurnDeg = 180;
inline constexpr double kReferenceDegToRad = std::numbers::pi / kReferenceHalfTurnDeg;

// Normaliza para (-180, 180]; o mesmo intervalo que os botões de girar já usavam na F29.
[[nodiscard]] inline double NormalizeReferenceAngle(double degrees) noexcept {
    double norm = std::fmod(degrees, kReferenceFullTurnDeg);
    if (norm > kReferenceHalfTurnDeg) {
        norm -= kReferenceFullTurnDeg;
    } else if (norm <= -kReferenceHalfTurnDeg) {
        norm += kReferenceFullTurnDeg;
    }
    return norm;
}

[[nodiscard]] inline QPointF RotateReferencePoint(double degrees, const QPointF& point) noexcept {
    const double rad = degrees * kReferenceDegToRad;
    const double cos_a = std::cos(rad);
    const double sin_a = std::sin(rad);
    return QPointF(point.x() * cos_a - point.y() * sin_a,
                   point.x() * sin_a + point.y() * cos_a);
}

class ReferenceBoard {
public:
    using Item = ReferenceItem;
    struct Scribble {
        QColor color;
        double width = 1;
        QPolygonF points;
    };

    static constexpr double kMinItemScale = 0.05;
    static constexpr double kMaxItemScale = 16;
    static constexpr double kItemRotationStepDeg = 5;

    [[nodiscard]] bool Empty() const noexcept { return items_.empty() && scribbles_.empty(); }
    [[nodiscard]] size_t Count() const noexcept { return items_.size(); }
    [[nodiscard]] const Item& At(size_t index) const noexcept { return items_[index]; }

    // nullopt quando a imagem é nula; o índice devolvido é a posição final (o item entra na frente).
    std::optional<size_t> Add(const QImage& image, const QPointF& center);
    std::optional<size_t> Insert(Item item);   // com tudo o que ela já tem
    void Replace(size_t index, Item item);
    void Remove(size_t index);
    [[nodiscard]] size_t BringToFront(size_t index);
    void Move(size_t index, const QPointF& delta);
    // Mantém `anchor` (coordenada do quadro) sob o mesmo ponto da imagem ao mudar a escala.
    void Scale(size_t index, double scale, const QPointF& anchor);
    void Rotate(size_t index, double degrees);
    void Place(size_t index, const QPointF& center, double scale, double degrees);

    // Índice do item mais à frente que cobre o ponto, ou -1.
    [[nodiscard]] int HitTest(const QPointF& board_point) const noexcept;
    // Cor do pixel do item mais à frente no ponto; QColor inválida se nenhum item cobre o ponto.
    [[nodiscard]] QColor ColorAt(const QPointF& board_point) const;
    // Caixa que envolve um item (com a escala e o giro dele), em coordenadas do quadro.
    [[nodiscard]] QRectF ItemBounds(size_t index) const noexcept;
    // Caixa envolvente de todos os itens (já com escala e giro de cada um), em coordenadas do quadro.
    [[nodiscard]] QRectF Bounds() const noexcept;

    // Riscos à mão por cima das imagens.
    [[nodiscard]] const std::vector<Scribble>& Scribbles() const noexcept { return scribbles_; }
    void BeginScribble(const QColor& color, double width, const QPointF& at);
    void ExtendScribble(const QPointF& to);   // o último
    void RemoveScribble(size_t index);
    void ClearScribbles() { scribbles_.clear(); }
    void MoveScribbles(const QPointF& delta);
    [[nodiscard]] int ScribbleNear(const QPointF& board_point, double reach) const;

private:
    std::vector<Item> items_;
    std::vector<Scribble> scribbles_;
};

} // namespace Draw
