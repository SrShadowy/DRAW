#pragma once

#include "../core/base/types.hpp"
#include <cstdint>
#include <vector>

namespace Draw {

// F63 — cobertura antisserrilhada de um polígono fechado (o laço desenhado à mão), uma linha de pixels
// por vez. Regra par-ímpar, a mesma de Selection::SelectPolygon. Na horizontal a cobertura é exata
// (o trecho de cada cruzamento dentro do pixel); na vertical, kPolygonCoverageSubrows amostras por
// linha. Pixel inteiro dentro = 255. Só aritmética: mesmo laço, mesmos bytes.
inline constexpr int32_t kPolygonCoverageSubrows = 16;

class PolygonCoverage {
public:
    // `clip`: o retângulo onde se pode escrever (o canvas). Menos de 3 pontos = vazio.
    PolygonCoverage(const std::vector<Vec2>& points, const RectI& clip);

    // Caixa dos pixels que o polígono pode tocar, já dentro de `clip` (semiaberta).
    [[nodiscard]] const RectI& Bounds() const noexcept { return bounds_; }

    // Cobertura (0–255) da linha `y` em Bounds(): `row[i]` é o pixel Bounds().x0 + i.
    void Row(int32_t y, std::vector<uint8_t>& row) const;

private:
    struct Edge {
        Vec2 a;
        Vec2 b;
    };

    [[nodiscard]] bool EdgeRows(const Edge& e, int32_t& first, int32_t& last) const noexcept;
    void IndexEdgesByRow();

    std::vector<Edge> edges_;
    // Arestas que cruzam cada linha de Bounds(), em CSR: as da linha y são
    // row_edges_[row_start_[y - y0] .. row_start_[y - y0 + 1]). Assim cada linha só olha as suas.
    std::vector<uint32_t> row_start_;
    std::vector<uint32_t> row_edges_;
    RectI bounds_;
};

} // namespace Draw
