#pragma once

#include "../core/base/types.hpp"
#include <cstdint>
#include <vector>

namespace Draw {

// F23 — região do balde: 1 bit por pixel sobre um retângulo do canvas (a área onde o balde pode agir:
// o canvas, ou o retângulo da seleção). Coordenadas sempre do canvas; fora do retângulo = desligado.
class FillMask {
public:
    FillMask() = default;
    FillMask(int32_t x0, int32_t y0, int32_t width, int32_t height);

    [[nodiscard]] bool Contains(int32_t x, int32_t y) const noexcept {
        return x >= x0_ && y >= y0_ && x < x0_ + width_ && y < y0_ + height_;
    }
    [[nodiscard]] bool Get(int32_t x, int32_t y) const noexcept {
        if (!Contains(x, y)) {
            return false;
        }
        const size_t idx = Index(x, y);
        return (bits_[idx / kWordBits] >> (idx % kWordBits)) & 1u;
    }
    // Get sem checar o retângulo: só para quem já garante Contains(x, y) (o flood-fill).
    [[nodiscard]] bool TestInside(int32_t x, int32_t y) const noexcept {
        const size_t idx = Index(x, y);
        return (bits_[idx / kWordBits] >> (idx % kWordBits)) & 1u;
    }
    void Set(int32_t x, int32_t y) noexcept;
    // Liga [x0, x1] (inclusivo) na linha y, palavra a palavra.
    void SetSpan(int32_t x0, int32_t x1, int32_t y) noexcept;
    // Desliga um pixel do retângulo (SetBounds() não encolhe).
    void ResetInside(int32_t x, int32_t y) noexcept {
        const size_t idx = Index(x, y);
        bits_[idx / kWordBits] &= ~(uint64_t{1} << (idx % kWordBits));
    }
    // Desliga o que está ligado em `other`, que tem o mesmo retângulo.
    void Subtract(const FillMask& other) noexcept;
    // Desliga [x0, x1] na linha y. SetBounds() não encolhe (continua cobrindo tudo que está ligado).
    void ClearSpan(int32_t x0, int32_t x1, int32_t y) noexcept;
    // Próximo trecho ligado da linha y em [from, limit): [run_x0, run_x1] inclusivo; false se não há.
    [[nodiscard]] bool NextRun(int32_t y, int32_t from, int32_t limit, int32_t& run_x0, int32_t& run_x1) const noexcept;

    // Retângulo inteiro e caixa dos bits ligados (vazia se nenhum); RectI é semiaberto (x1, y1 fora).
    [[nodiscard]] RectI Extent() const noexcept { return RectI(x0_, y0_, x0_ + width_, y0_ + height_); }
    [[nodiscard]] const RectI& SetBounds() const noexcept { return set_bounds_; }
    [[nodiscard]] bool IsEmpty() const noexcept { return set_bounds_.IsEmpty(); }

    // F23e: liga o que está ligado em `other`; desliga o que NÃO está ligado em `other`; todo pixel
    // ligado aqui também está ligado em `other`? (por trechos, nos dois retângulos)
    void UnionWith(const FillMask& other) noexcept;
    void IntersectWith(const FillMask& other) noexcept;
    [[nodiscard]] bool ContainedIn(const FillMask& other) const noexcept;

    // Vizinhos ligados no 3×3 em volta de (x, y), sem o centro (borda suave).
    [[nodiscard]] int NeighborCount(int32_t x, int32_t y) const noexcept;

private:
    static constexpr size_t kWordBits = 64;

    [[nodiscard]] size_t Index(int32_t x, int32_t y) const noexcept {
        return static_cast<size_t>(y - y0_) * static_cast<size_t>(width_) + static_cast<size_t>(x - x0_);
    }

    // Primeiro índice em [idx, end) cujo bit vale `value` (end se nenhum).
    [[nodiscard]] size_t FindBit(size_t idx, size_t end, bool value) const noexcept;

    std::vector<uint64_t> bits_;
    RectI set_bounds_;
    int32_t x0_ = 0;
    int32_t y0_ = 0;
    int32_t width_ = 0;
    int32_t height_ = 0;
};

// Expande (radius > 0) ou contrai (radius < 0) a região por um disco de raio |radius| px, sem sair do
// retângulo da máscara. Contrair só recua de pixel desligado DENTRO do retângulo: a borda do canvas ou
// da seleção não conta como fora da região. Memória: 2·|radius| + 1 linhas da área avaliada.
[[nodiscard]] FillMask MorphFillMask(const FillMask& mask, int32_t radius);

// F23d — vedar vãos: desliga de `fillable` todo pixel a até `radius` px (disco) de um pixel DESLIGADO do
// retângulo. Mesmo resultado de MorphFillMask(fillable, -radius), mas só trabalha em volta da borda
// do que está desligado (o pixel desligado mais próximo sempre tem um vizinho ligado).
[[nodiscard]] FillMask SealGaps(const FillMask& fillable, int32_t radius);

// F23d: devolve `region` (uma área de `sealed`) até a linha, andando só por pixels pintáveis (vizinhança
// 4: não atravessa linha de 1 px na diagonal). As outras áreas vedadas crescem junto, no mesmo passo, e
// cada pixel fica com quem chegou primeiro: as pontas finas são pintadas até o fim e, numa abertura,
// a tinta para no meio. Anda até `reach` px: o de sempre é kReclaimReachPerRadius × raio da vedação.
inline constexpr int32_t kReclaimReachPerRadius = 32;
inline constexpr int32_t kReclaimWholeArea = 1 << 28;   // sem limite (cabe em contas com coordenadas)
[[nodiscard]] FillMask ReclaimToLine(const FillMask& region, const FillMask& sealed, const FillMask& fillable,
                                     int32_t reach);

} // namespace Draw
