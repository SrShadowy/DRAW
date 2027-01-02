#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include "../core/history/history_manager.hpp"
#include <memory>
#include <vector>
#include <utility>

namespace Draw {

class MoveTool {
public:
    MoveTool() = default;
    ~MoveTool() = default;

    [[nodiscard]] bool IsActive() const noexcept { return is_active_; }

    // Quanto o arraste andou; vale também depois do MouseRelease, até o próximo MousePress.
    [[nodiscard]] std::pair<int32_t, int32_t> LastOffset() const noexcept { return {last_dx_, last_dy_}; }

    // Inicia a movimentação na posição canvas_pos. `target_ids` = camadas que andam juntas (F39:
    // seleção do painel ou conteúdo de um grupo, ver CollectGestureTargets); vazio = só a camada
    // ativa, com as guardas de sempre (visível, desbloqueada, com conteúdo).
    bool MousePress(Canvas& canvas, Vec2 canvas_pos, const std::vector<int>& target_ids = {});

    // Desloca a camada ativa para a posição atual canvas_pos
    bool MouseMove(Canvas& canvas, Vec2 canvas_pos, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

    // Arraste no ritmo da tela: anota a posição sem refazer as camadas (false = o deslocamento não
    // mudou); ApplyRequestedMove faz o deslocamento da última posição anotada. Quem usa aplica
    // antes de MouseRelease; Cancel descarta o que faltava.
    bool RequestMove(Vec2 canvas_pos);
    bool ApplyRequestedMove(Canvas& canvas, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

    // Finaliza o arrasto e grava no histórico se houve deslocamento
    bool MouseRelease(Canvas& canvas, HistoryManager& history, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

    // Cancela o movimento em andamento e restaura o estado original
    void Cancel(Canvas& canvas, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles);

    // Executa um deslocamento direto (usado por atalhos e botões de nudge 1px). `target_ids` como
    // em MousePress. Várias camadas viram um passo de desfazer só, e toques seguidos também (F36a).
    static bool Nudge(Canvas& canvas, HistoryManager& history, int32_t dx, int32_t dy,
                      std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles,
                      const std::vector<int>& target_ids = {});

    // Uma camada que anda no gesto, com o que ela tinha antes de andar.
    struct MovedLayer {
        int id = 0;
        SparseGrid orig_grid;
        bool has_mask = false;
        SparseGrid orig_mask_grid;
        // Linework: o passo de seta que este continua (nulo = passo novo).
        std::shared_ptr<LineworkChangeLog> continued_linework;
        SparseGrid orig_wet_grid;   // F21h: a umidade anda com a tinta
    };

private:
    bool is_active_ = false;
    std::vector<MovedLayer> layers_;
    Vec2 start_pos_{0, 0};
    int32_t last_dx_ = 0;
    int32_t last_dy_ = 0;
    int32_t requested_dx_ = 0;   // deslocamento anotado, igual a last_* quando não falta aplicar
    int32_t requested_dy_ = 0;

    bool had_selection_ = false;
    Selection orig_selection_;
};

} // namespace Draw
