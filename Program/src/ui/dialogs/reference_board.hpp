#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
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
    struct Item {
        QImage image;
        QPointF center;             // centro no quadro
        double scale = 1;           // tamanho da própria imagem
        double rotation_deg = 0;    // giro da própria imagem
    };

    static constexpr double kMinItemScale = 0.05;
    static constexpr double kMaxItemScale = 16;
    static constexpr double kItemRotationStepDeg = 5;

    [[nodiscard]] bool Empty() const noexcept { return items_.empty(); }
    [[nodiscard]] size_t Count() const noexcept { return items_.size(); }
    [[nodiscard]] const Item& At(size_t index) const noexcept { return items_[index]; }

    // nullopt quando a imagem é nula; o índice devolvido é a posição final (o item entra na frente).
    std::optional<size_t> Add(const QImage& image, const QPointF& center);
    void Remove(size_t index);
    [[nodiscard]] size_t BringToFront(size_t index);
    void Move(size_t index, const QPointF& delta);
    // Mantém `anchor` (coordenada do quadro) sob o mesmo ponto da imagem ao mudar a escala.
    void Scale(size_t index, double scale, const QPointF& anchor);
    void Rotate(size_t index, double degrees);

    // Índice do item mais à frente que cobre o ponto, ou -1.
    [[nodiscard]] int HitTest(const QPointF& board_point) const noexcept;
    // Cor do pixel do item mais à frente no ponto; QColor inválida se nenhum item cobre o ponto.
    [[nodiscard]] QColor ColorAt(const QPointF& board_point) const;
    // Caixa envolvente de todos os itens (já com escala e giro de cada um), em coordenadas do quadro.
    [[nodiscard]] QRectF Bounds() const noexcept;

private:
    [[nodiscard]] static bool Contains(const Item& item, const QPointF& board_point) noexcept;

    std::vector<Item> items_;
};

} // namespace Draw
