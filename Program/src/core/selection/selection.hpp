#pragma once

#include "../base/types.hpp"
#include "../tiles/sparse_grid.hpp"
#include <vector>

namespace Draw {

class Canvas;

enum class SelectionKind : uint8_t {
    None = 0,
    Rect,
    Mask
};

// Como uma nova seleção se combina com a existente (Shift = Add, Ctrl = Subtract na UI)
enum class SelectionCombineMode : uint8_t {
    Replace = 0,
    Add,
    Subtract
};

// Limite do campo "pixels" de expandir/encolher a borda. Disco de raio N custa O(área × N) na
// máscara; 64 mantém a operação instantânea mesmo numa seleção grande.
inline constexpr int32_t kMaxSelectionMorphPx = 64;

// Sistema de Seleção Avançado estilo PaintTool SAI / AzPainter
// Suporta Bounding Box Retangular, Laço Poligonal Livre e Varinha Mágica (Flood Selection)
class Selection {
public:
    Selection() noexcept = default;
    ~Selection() noexcept = default;
    Selection(const Selection&) = default;
    Selection& operator=(const Selection&) = default;
    Selection(Selection&&) noexcept = default;
    Selection& operator=(Selection&&) noexcept = default;

    [[nodiscard]] bool HasSelection() const noexcept { return kind_ != SelectionKind::None; }
    [[nodiscard]] SelectionKind Kind() const noexcept { return kind_; }
    [[nodiscard]] const RectI& Bounds() const noexcept { return bounds_; }
    [[nodiscard]] const SparseGrid& MaskGrid() const noexcept { return mask_grid_; }
    // Muda a cada mutação; único entre todas as seleções (permite cache de contorno na UI)
    [[nodiscard]] uint64_t Revision() const noexcept { return revision_; }

    // Histórico: cópia leve que COMPARTILHA os ladrilhos da máscara (a escrita seguinte copia o
    // ladrilho antes de mexer) e restauração que reusa a mesma divisão. SameState compara o
    // conteúdo (tipo, caixa e máscara), não a revisão: duas seleções iguais têm revisões diferentes.
    [[nodiscard]] Selection SharedSnapshot() const;
    void AssignShared(const Selection& other);
    [[nodiscard]] bool SameState(const Selection& other) const;

    void Clear() noexcept;
    void SelectRect(const RectI& rect) noexcept;
    void SelectAll(int32_t w, int32_t h) noexcept;
    void SelectPolygon(const std::vector<Vec2>& points, int32_t canvas_w, int32_t canvas_h);
    void SelectWand(const Canvas& canvas, int32_t start_x, int32_t start_y, int tolerance);
    // F23f: seleção a partir de uma máscara pronta (alfa > 0 = selecionado) e da caixa dela
    // (semiaberta). Máscara vazia = sem seleção.
    void SelectMask(SparseGrid&& mask, const RectI& bounds);
    void Invert(int32_t w, int32_t h);
    void Translate(int32_t dx, int32_t dy) noexcept;
    // Cresce (delta > 0) ou encolhe (delta < 0) a borda em |delta| px, presa ao canvas.
    // round_corner usa um disco (cantos arredondados); sem ele o elemento estruturante é quadrado.
    void Morph(int32_t delta_px, bool round_corner, int32_t canvas_w, int32_t canvas_h);
    void Combine(const Selection& stroke, SelectionCombineMode mode, int32_t canvas_w, int32_t canvas_h);

    [[nodiscard]] inline bool IsSelected(int32_t x, int32_t y) const noexcept {
        if (kind_ == SelectionKind::None) {
            return true;
        }
        if (!bounds_.Contains(x, y)) {
            return false;
        }
        if (kind_ == SelectionKind::Rect) {
            return true;
        }
        return mask_grid_.GetPixel(x, y).a > 0;
    }

private:
    void Touch() noexcept;

    uint64_t revision_ = 0;
    SelectionKind kind_ = SelectionKind::None;
    RectI bounds_;
    SparseGrid mask_grid_;
};

} // namespace Draw
