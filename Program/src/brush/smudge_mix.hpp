#pragma once

#include "../core/effects/wet_paint.hpp"
#include "color_mix.hpp"
#include "smudge_source.hpp"
#include <vector>

namespace Draw {

struct BrushParams;

// Lado do patch do dedo em pixels: cobre o maior dab possível do traço (tamanho máximo, ponta
// rotacionada). Não muda durante o traço (brush_engine_smudge.cpp).
[[nodiscard]] int32_t SmudgePatchExtent(const BrushParams& params) noexcept;

// Tinta no espaço de mistura, ponderada pela quantidade: c = a · EncodeMix(cor), a em [0, 1].
struct MixInk {
    MixVector c{};
    float a = 0.0f;
};

// Teto do cache de codificação do patch, em células (1024² ≈ 28 MB). O pincel vai a 5000 px: acima
// do teto o patch não guarda cache e cada carimbo recodifica o que lê, como antes do cache.
inline constexpr size_t kMaxEncodedCacheCells = size_t{1} << 20;

// Codificação de uma cor do canvas guardada pelo patch. A chave é a própria cor: a entrada só vale
// se a cor bater, então nunca devolve valor errado, no máximo deixa de acertar. Alfa 0 = vazia.
struct EncodedUnder {
    Color32 color = Color32::Transparent();
    MixVector value{};
};

// Mistura dentro da ponta: abaixo disto a ponta não carrega tinta que dê uma cor média.
inline constexpr double kMinTipInk = 1e-6;

struct MixPaintLoad;   // tinta própria reposta a cada carimbo (smudge_mix.cpp)

// Patch do dedo para mistura perceptual/pigmento e para o dedo com tinta própria. Mesmo modelo do
// SmudgeAccumulator (ficha 15), que continua sendo o caminho do dedo normal sem tinta.
class SmudgeMixPatch {
public:
    void Reset() noexcept { ready_ = false; }
    // Devolve a memória do patch e do cache (fim do traço).
    void Release() noexcept;

    // Absorve o canvas sob o patch e, depois, repõe `load_amount` [0, 1] do patch com `load_color`
    // (tinta própria; 0 = sem carga). As duas coisas no mesmo laço: uma passada pelas células.
    // `wet` (F21h): cada pixel absorvido pesa pela umidade dele; inativo = como antes.
    void Update(const SparseGrid& grid, Vec2 center, int32_t extent,
                int32_t canvas_w, int32_t canvas_h, double keep, ColorMixMode mode,
                Color32 load_color, double load_amount, const WetPickup& wet = {});

    // Mistura dentro da ponta (smudge_tip_mix): cada célula puxa `amount` [0, 1] da sua cor para a cor
    // média do que o carimbo de centro `center` e raio `radius` (pixels do canvas) carrega. A
    // quantidade de tinta de cada célula não muda. Chamar depois de Update.
    void MixAcrossTip(Vec2 center, double radius, double amount);

    [[nodiscard]] bool IsReady() const noexcept { return ready_; }
    [[nodiscard]] ColorMixMode Mode() const noexcept { return mode_; }
    [[nodiscard]] int32_t X0() const noexcept { return x0_; }
    [[nodiscard]] int32_t Y0() const noexcept { return y0_; }
    [[nodiscard]] int32_t Size() const noexcept { return size_; }   // lado em pixels
    [[nodiscard]] int32_t Step() const noexcept { return grid_.step; }
    [[nodiscard]] size_t CellCount() const noexcept { return cells_.size(); }
    // (x, y) em pixels do canvas, dentro do patch; só com Step() == 1 (célula = pixel).
    [[nodiscard]] const MixInk& At(int32_t x, int32_t y) const noexcept {
        return cells_[static_cast<size_t>(y - y0_) * size_ + (x - x0_)];
    }
    // Com Step() > 1 (patch acima de kSmudgePatchMaxCells): bilinear entre células.
    [[nodiscard]] MixInk Sample(int32_t x, int32_t y) const noexcept;
    [[nodiscard]] BilinearRow SampleRow(int32_t y) const noexcept {
        return BilinearTap::RowAt(y - y0_, grid_.step, grid_.cells);
    }
    [[nodiscard]] MixInk SampleWithRow(int32_t x, const BilinearRow& row) const noexcept;
    // A parte da amostra que só depende de x (tem uma divisão inteira): quem percorre um ladrilho calcula
    // uma vez por coluna, com a linha vazia, e soma os deslocamentos de cada linha (smudge_mix_stamp.cpp).
    [[nodiscard]] BilinearTap SampleColumn(int32_t x) const noexcept {
        return BilinearTap::ColAt(x - x0_, BilinearRow{}, grid_.step, grid_.cells);
    }
    [[nodiscard]] const MixInk* Cells() const noexcept { return cells_.data(); }

    // Cache de codificação indexado pela posição no canvas módulo o lado do patch: dentro da janela
    // do patch cada pixel tem a sua entrada. Entre carimbos o patch anda poucos pixels e só o que o
    // carimbo anterior pintou muda, então Update recodifica só isso, e o carimbo reaproveita o que
    // Update acabou de ler. Linha `y` do canvas; a coluna sai de WrapCoord(x). nullptr = sem cache
    // (patch acima de kMaxEncodedCacheCells).
    [[nodiscard]] const EncodedUnder* EncodedRow(int32_t y) const noexcept {
        if (encoded_.empty()) {
            return nullptr;
        }
        return encoded_.data() + static_cast<size_t>(WrapCoord(y)) * size_;
    }
    [[nodiscard]] int32_t WrapCoord(int32_t v) const noexcept {
        const int32_t m = v % size_;
        return (m < 0) ? m + size_ : m;
    }

private:
    void UpdateCoarse(const SmudgeTileView& view, const SmudgeTileView* wet_view, const WetPickup& wet,
                      int32_t canvas_w, int32_t canvas_h, float k, const MixPaintLoad& load);

    std::vector<MixInk> cells_;
    std::vector<EncodedUnder> encoded_;   // vazio = sem cache (também com Step() > 1)
    SmudgePatchGrid grid_;
    ColorMixMode mode_ = ColorMixMode::Regular;
    int32_t x0_ = 0;
    int32_t y0_ = 0;
    int32_t size_ = 0;
    bool ready_ = false;
};

} // namespace Draw
