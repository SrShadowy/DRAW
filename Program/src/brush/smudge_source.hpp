#pragma once

#include "../core/tiles/sparse_grid.hpp"
#include "../core/tiles/tile.hpp"
#include "../core/base/types.hpp"
#include <vector>

namespace Draw {

// Tinta em RGBA PRE-MULTIPLICADO [0, 255]. Pre-multiplicar faz o transparente "diluir" a tinta
// (a quantidade cai) sem puxar a cor para preto.
struct SmudgeInk {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

// Lado máximo do patch do dedo, em células. Até aqui cada célula é um pixel. Acima (pincel até 5000 px),
// cada célula cobre um bloco step×step e guarda a média dele: a memória do patch fica limitada a
// 2048² células (normal 64 MB, mistura 112 MB) em vez de crescer com o quadrado do pincel.
inline constexpr int32_t kSmudgePatchMaxCells = 2048;

// Grade do patch: `cells` células por lado, cada uma cobrindo `step`×`step` pixels.
struct SmudgePatchGrid {
    int32_t step = 1;
    int32_t cells = 1;

    [[nodiscard]] int32_t PixelSide() const noexcept { return step * cells; }
    // `extent` = lado desejado em pixels; step 1 até kSmudgePatchMaxCells.
    [[nodiscard]] static SmudgePatchGrid ForExtent(int32_t extent) noexcept;
};

// Amostra bilinear de um patch com step > 1: as 4 células vizinhas do pixel (px, py), relativo ao canto
// do patch, e os pesos. O centro da célula i fica no pixel (i + ½)·step − ½; fora dos centros extremos,
// repete a borda.
struct BilinearRow {
    size_t row0_offset = 0;
    size_t row1_offset = 0;
    float ty{};
};

struct BilinearTap {
    size_t i00 = 0;   // (linha 0, coluna 0)
    size_t i01 = 0;
    size_t i10 = 0;
    size_t i11 = 0;
    float tx{};
    float ty{};

    [[nodiscard]] static BilinearTap At(int32_t px, int32_t py, int32_t step, int32_t cells) noexcept;
    [[nodiscard]] static BilinearRow RowAt(int32_t py, int32_t step, int32_t cells) noexcept;
    [[nodiscard]] static BilinearTap ColAt(int32_t px, const BilinearRow& row, int32_t step, int32_t cells) noexcept;
};

[[nodiscard]] inline float Bilerp(const BilinearTap& tap, float v00, float v01, float v10, float v11) noexcept {
    const float top = v00 + (v01 - v00) * tap.tx;
    const float bottom = v10 + (v11 - v10) * tap.tx;
    return top + (bottom - top) * tap.ty;
}

// Linhas de células por fatia de trabalho na absorção do patch em blocos.
inline constexpr int kSmudgeCoarseRowChunk = 8;
// O mesmo no patch de passo 1 com mistura (pincel até ~2000 px): as linhas do meio, onde a tinta
// acabou de mudar, pedem recodificação; as das pontas saem do cache. Em fatias fixas umas threads
// acabavam cedo e esperavam as outras (thread mais lenta 1,43 ms por carimbo, média 0,83).
inline constexpr int kSmudgeFineRowChunk = 2;

// Patch em blocos (step > 1) maior que a folha: fora dela vale a borda repetida, então células
// inteiras leem sempre o mesmo pixel. Em vez de refazer a mesma conta, quem absorve calcula uma
// célula de cada lado e copia. O resultado é idêntico: as cópias fariam as mesmas somas, na mesma
// ordem, com os mesmos valores.
struct SmudgeOutsideCells {
    int32_t left_end = 0;       // células [0, left_end) estão inteiras à esquerda da folha
    int32_t right_begin = 0;    // células [right_begin, cells) estão inteiras à direita

    [[nodiscard]] static SmudgeOutsideCells Columns(int32_t patch_x0, int32_t step, int32_t cells,
                                                    int32_t canvas_w) noexcept;
    // Todas as linhas de pixel da linha de células `cell_row` caem na mesma linha da folha (a de cima
    // ou a de baixo)? Devolve 0 = não, 1 = acima, 2 = abaixo. Linhas de células vizinhas com o mesmo
    // valor diferente de zero leem exatamente os mesmos pixels.
    [[nodiscard]] static int RowEdge(int32_t patch_y0, int32_t step, int32_t cell_row, int32_t canvas_h) noexcept;

    // Copia a célula calculada de cada lado para as outras do mesmo lado.
    template <typename Cell>
    void Spread(Cell* sums, int32_t cells) const noexcept {
        for (int32_t ci = 1; ci < left_end; ++ci) {
            sums[ci] = sums[0];
        }
        for (int32_t ci = right_begin + 1; ci < cells; ++ci) {
            sums[ci] = sums[right_begin];
        }
    }
    // A próxima célula a calcular depois de `ci`: pula as cópias.
    [[nodiscard]] int32_t Next(int32_t ci, int32_t cells) const noexcept {
        if (ci + 1 < left_end) {
            return left_end;
        }
        return (ci >= right_begin) ? cells : ci + 1;
    }
};

// Ponteiros dos tiles de uma regiao, resolvidos UMA vez fora de qualquer laco de pixel
// (inviolavel 4). At() faz apenas aritmetica e indexacao, sem hash lookup.
struct SmudgeTileView {
    int32_t min_tx = 0;
    int32_t min_ty = 0;
    int32_t cols = 0;
    int32_t rows = 0;
    std::vector<const Color32*> data;

    // Regiao em pixels de canvas, limites INCLUSIVOS.
    [[nodiscard]] static SmudgeTileView Resolve(const SparseGrid& grid,
                                                int32_t x0, int32_t y0,
                                                int32_t x1, int32_t y1);

    [[nodiscard]] Color32 At(int32_t x, int32_t y) const noexcept;

    // out[i] = At(clamp(x0 + i, 0, canvas_w - 1), y) para i em [0, count): a borda se repete fora do
    // canvas. Copia um trecho por tile em vez de resolver o tile a cada pixel.
    void CopyClampedRow(int32_t y, int32_t x0, int32_t count, int32_t canvas_w, Color32* out) const noexcept;
};

// Patch de tinta carregado pela ponta do dedo (agents/15_smudge_finger_spec.md).
// A cada dab: acc = keep·acc + (1 − keep)·I, com I = pixels sob a ponta ANTES de pintar.
// Depois o dab deposita `acc` no canvas, incluindo alfa. Consequencias:
//   - no vazio, I e transparente -> a tinta dilui ate sumir (degrade para transparente);
//   - sobre outra cor, a tinta converge para ela (mistura progressiva ate borrar por completo);
//   - o patch preserva a estrutura sob a ponta (estrias arrastadas), nao so uma cor media.
class SmudgeAccumulator {
public:
    void Reset() noexcept { ready_ = false; }
    // Devolve a memória do patch (fim do traço): num dedo gigante são centenas de MB.
    void Release() noexcept;

    // `extent`: lado do patch em pixels, fixado no primeiro dab do traco.
    void Update(const SparseGrid& grid, Vec2 center, int32_t extent,
                int32_t canvas_w, int32_t canvas_h, double keep);

    // nullptr fora do patch (o dab nao deve tocar esse pixel). Com Step() > 1, a célula do pixel.
    [[nodiscard]] const SmudgeInk* Find(int32_t x, int32_t y) const noexcept;
    // Tinta no pixel (x, y) do canvas, dentro do patch, para Step() > 1 (bilinear entre células).
    [[nodiscard]] SmudgeInk Sample(int32_t x, int32_t y) const noexcept;
    [[nodiscard]] BilinearRow SampleRow(int32_t y) const noexcept {
        return BilinearTap::RowAt(y - y0_, grid_.step, grid_.cells);
    }
    [[nodiscard]] SmudgeInk SampleWithRow(int32_t x, const BilinearRow& row) const noexcept;

    [[nodiscard]] int32_t X0() const noexcept { return x0_; }
    [[nodiscard]] int32_t Y0() const noexcept { return y0_; }
    [[nodiscard]] int32_t Size() const noexcept { return size_; }   // lado em pixels
    [[nodiscard]] int32_t Step() const noexcept { return grid_.step; }
    [[nodiscard]] size_t CellCount() const noexcept { return cells_.size(); }
    [[nodiscard]] bool IsReady() const noexcept { return ready_; }
    // Alguma célula do patch carrega tinta (alfa > 0)? Com o patch todo transparente, depositá-lo
    // sobre um ladrilho vazio não muda nenhum pixel. Para na primeira célula com tinta.
    [[nodiscard]] bool HasInk() const noexcept;
    // Linha de células = linha de pixels; nullptr com Step() > 1 (usar Sample).
    [[nodiscard]] const SmudgeInk* RowData(int32_t y) const noexcept {
        const int32_t j = y - y0_;
        if (!ready_ || grid_.step != 1 || j < 0 || j >= size_) {
            return nullptr;
        }
        return cells_.data() + static_cast<size_t>(j) * size_;
    }

private:
    void UpdateCoarse(const SmudgeTileView& view, int32_t canvas_w, int32_t canvas_h, float k, float s);

    std::vector<SmudgeInk> cells_;
    SmudgePatchGrid grid_;
    int32_t x0_ = 0;
    int32_t y0_ = 0;
    int32_t size_ = 0;
    bool ready_ = false;
};

[[nodiscard]] int32_t FloorDivTile(int32_t v) noexcept;

} // namespace Draw
