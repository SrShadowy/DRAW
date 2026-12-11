#pragma once

#include "../core/canvas.hpp"
#include "../core/types.hpp"
#include "../core/history_manager.hpp"
#include <vector>
#include <utility>

namespace Draw {

class MoveTool {
public:
    MoveTool() = default;
    ~MoveTool() = default;

    [[nodiscard]] bool IsActive() const noexcept { return is_active_; }

    // Inicia a movimentação da camada ativa na posição canvas_pos
    bool MousePress(Canvas& canvas, Vec2 canvas_pos);

    // Desloca a camada ativa para a posição atual canvas_pos
    bool MouseMove(Canvas& canvas, Vec2 canvas_pos, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

    // Finaliza o arrasto e grava no histórico se houve deslocamento
    bool MouseRelease(Canvas& canvas, HistoryManager& history, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

    // Cancela o movimento em andamento e restaura o estado original
    void Cancel(Canvas& canvas, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

    // Executa um deslocamento direto (usado por atalhos e botões de nudge 1px)
    static bool Nudge(Canvas& canvas, HistoryManager& history, int32_t dx, int32_t dy,
                      std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

private:
    bool is_active_ = false;
    int active_layer_id_ = 0;
    Vec2 start_pos_{0, 0};
    int32_t last_dx_ = 0;
    int32_t last_dy_ = 0;

    SparseGrid orig_grid_;
    bool has_mask_ = false;
    SparseGrid orig_mask_grid_;
    SparseGrid orig_wet_grid_;   // F21h: a umidade anda com a tinta

    bool had_selection_ = false;
    Selection orig_selection_;
};

} // namespace Draw
