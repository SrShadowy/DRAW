#pragma once

#include "../base/types.hpp"
#include "../tiles/tile.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Draw {

// F22 — campo de deslocamento do liquify.
//
// O campo diz, para cada ponto do canvas, DE ONDE vem o pixel que aparece ali: o pixel em p sai do
// original em p + d(p). As pinceladas só mexem no campo; os pixels são sempre reamostrados do
// original, uma vez só (passar dez vezes não borra dez vezes).
//
// O campo vive numa malha de nós a cada kLiquifyCellPx pixels (o nó (gx, gy) fica no pixel
// (gx*célula, gy*célula)) e entre os nós é interpolado. É esparso: os nós são guardados em blocos
// do tamanho de um ladrilho de pixels, e bloco todo zero não existe.
inline constexpr int32_t kLiquifyCellShift = 2;
inline constexpr int32_t kLiquifyCellPx = 1 << kLiquifyCellShift;
inline constexpr int32_t kLiquifyNodeTileShift = Tile::COORD_SHIFT - kLiquifyCellShift;
inline constexpr int32_t kLiquifyNodesPerTile = 1 << kLiquifyNodeTileShift;
inline constexpr int32_t kLiquifyNodeMask = kLiquifyNodesPerTile - 1;
inline constexpr size_t kLiquifyNodeCount =
    static_cast<size_t>(kLiquifyNodesPerTile) * static_cast<size_t>(kLiquifyNodesPerTile);
// Nó parado: o pixel ali é o do original, copiado sem conta.
inline constexpr float kLiquifyNoShift = 0;

// Região de nós copiada do campo para memória contínua: quem carimba ou reamostra lê e escreve
// aqui, e o campo esparso só é consultado por bloco (nenhuma busca dentro do laço de nós).
struct LiquifyNodeBlock {
    RectI nodes;             // semiaberta, em coordenadas de nó
    std::vector<float> dx;   // Width() * Height(), linha a linha
    std::vector<float> dy;

    [[nodiscard]] int32_t Width() const noexcept { return nodes.Width(); }
    [[nodiscard]] int32_t Height() const noexcept { return nodes.Height(); }
    [[nodiscard]] size_t Index(int32_t gx, int32_t gy) const noexcept {
        return static_cast<size_t>(gy - nodes.y0) * static_cast<size_t>(Width()) +
               static_cast<size_t>(gx - nodes.x0);
    }
    // Deixa a região pronta, com todos os nós em zero.
    void Reset(const RectI& region);
};

class LiquifyField {
public:
    struct NodeTile {
        std::array<float, kLiquifyNodeCount> dx{};
        std::array<float, kLiquifyNodeCount> dy{};
    };

    // Cópia barata: os blocos são divididos e quem escrever depois copia o seu antes. É o que
    // guarda o campo de antes de cada gesto.
    LiquifyField() = default;
    LiquifyField(const LiquifyField&) = default;
    LiquifyField& operator=(const LiquifyField&) = default;
    LiquifyField(LiquifyField&&) noexcept = default;
    LiquifyField& operator=(LiquifyField&&) noexcept = default;

    [[nodiscard]] bool IsZero() const noexcept { return tiles_.empty(); }
    void Clear() noexcept { tiles_.clear(); }
    // O mesmo campo com todos os deslocamentos multiplicados por `factor` (0 = vazio, 1 = igual).
    [[nodiscard]] LiquifyField Scaled(double factor) const;

    // Copia os nós de `region` para `out` (nó sem bloco = zero).
    void Gather(const RectI& region, LiquifyNodeBlock& out) const;
    // Grava de volta os nós de `region` a partir de `block` (que precisa conter a região). Bloco que
    // fica todo zero é removido.
    void Scatter(const LiquifyNodeBlock& block, const RectI& region);

    [[nodiscard]] size_t TileCount() const noexcept { return tiles_.size(); }
    [[nodiscard]] size_t MemoryBytes() const noexcept { return tiles_.size() * sizeof(NodeTile); }

private:
    std::unordered_map<uint64_t, std::shared_ptr<NodeTile>> tiles_;
};

// Nós de que depende o desenho do ladrilho de pixels (tx, ty): os do próprio bloco mais a primeira
// linha e a primeira coluna dos vizinhos, que fecham a última célula.
[[nodiscard]] constexpr RectI LiquifyNodesOfPixelTile(int32_t tx, int32_t ty) noexcept {
    return RectI(tx * kLiquifyNodesPerTile, ty * kLiquifyNodesPerTile,
                 (tx + 1) * kLiquifyNodesPerTile + 1, (ty + 1) * kLiquifyNodesPerTile + 1);
}

} // namespace Draw
