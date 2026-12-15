#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/tool_id.hpp"
#include "../core/base/types.hpp"
#include "../io/user_settings_bucket_io.hpp"
#include <vector>
#include <unordered_map>

namespace Draw {

class SelectionTool {
public:
    static constexpr int kDefaultWandTolerance = 15;

    SelectionTool() = default;
    ~SelectionTool() = default;

    void Begin(ToolId tool_id,
               Vec2 c_pos,
               Canvas& canvas,
               int tolerance = kDefaultWandTolerance,
               SelectionCombineMode mode = SelectionCombineMode::Replace);
    // F23f: a varinha com as opções de detecção do balde (origem, tolerância, vãos, expandir/contrair).
    void Begin(ToolId tool_id,
               Vec2 c_pos,
               Canvas& canvas,
               const BucketSettings& wand_options,
               SelectionCombineMode mode);
    void Update(ToolId tool_id, Vec2 c_pos);
    void End(ToolId tool_id, Vec2 c_pos, Canvas& canvas);
    void Clear() noexcept;

    // Operações em Pixels no Canvas dentro da Seleção (Clip Studio Paint style)
    static RectI ClearSelectedPixels(Canvas& canvas, std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);
    static RectI FillSelection(Canvas& canvas, Color32 color, std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);

    [[nodiscard]] bool IsActive() const noexcept { return is_active_; }
    // Estado da seleção antes do gesto; o dispatcher usa ao soltar para gravar um passo só.
    [[nodiscard]] const Selection& BeforeSelection() const noexcept { return before_selection_; }
    [[nodiscard]] SelectionCombineMode CombineMode() const noexcept { return combine_mode_; }
    [[nodiscard]] Vec2 StartPos() const noexcept { return start_pos_; }
    [[nodiscard]] Vec2 CurrentPos() const noexcept { return current_pos_; }
    [[nodiscard]] const std::vector<Vec2>& LassoPoints() const noexcept { return lasso_points_; }

    // Caneta e borracha de seleção: espessura do traço (definir antes de Begin) e o caminho em
    // andamento, para a prévia. A caneta soma (ou tira, com a tecla de subtrair); a borracha tira.
    void SetBrushDiameter(double diameter_px) noexcept { brush_diameter_ = diameter_px; }
    [[nodiscard]] double BrushDiameter() const noexcept { return brush_diameter_; }
    [[nodiscard]] const std::vector<Vec2>& BrushPoints() const noexcept { return brush_points_; }

private:
    static constexpr size_t kMinLassoPoints = 3;

    void ApplyShape(Canvas& canvas, Selection&& shape) const;

    bool is_active_ = false;
    SelectionCombineMode combine_mode_ = SelectionCombineMode::Replace;
    Selection before_selection_;
    Vec2 start_pos_{0, 0};
    Vec2 current_pos_{0, 0};
    std::vector<Vec2> lasso_points_;
    double brush_diameter_ = 1;
    std::vector<Vec2> brush_points_;
};

} // namespace Draw
