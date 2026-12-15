#pragma once

#include "../../core/canvas/canvas.hpp"
#include <vector>

namespace Draw {

// Estado de seleção múltipla de camadas identificado estritamente por Layer::Id() (Invariante I1).
class LayerSelectionState {
public:
    LayerSelectionState() = default;

    void Clear() noexcept;
    void SelectSingle(int layer_id) noexcept;

    // Alterna um ID individualmente (Ctrl+Clique). Retorna o ID que deve permanecer ativo.
    int ToggleCtrl(int layer_id, int current_active_id) noexcept;

    // Seleciona um intervalo contíguo na ordem visual do painel (Shift+Clique / Ctrl+Shift+Clique).
    // Retorna o ID que deve ficar ativo.
    int SelectRange(int target_id,
                    const std::vector<int>& visible_ids_top_to_bottom,
                    int fallback_anchor_id,
                    bool additive) noexcept;

    // Aplica clique (Simples / Ctrl / Shift) no Canvas e retorna o índice da camada ativa resultante (-1 se inválido).
    int ApplyClick(Canvas& canvas,
                   size_t layer_idx,
                   bool shift_held,
                   bool ctrl_held,
                   const std::vector<int>& visible_ids_top_to_bottom) noexcept;

    // Remove IDs que não existem mais no Canvas e garante ao menos a camada ativa se válida.
    void PruneMissing(const Canvas& canvas, int active_layer_id) noexcept;

    [[nodiscard]] bool IsSelected(int layer_id) const noexcept;
    [[nodiscard]] size_t Count() const noexcept { return selected_ids_.size(); }
    [[nodiscard]] int AnchorId() const noexcept { return anchor_id_; }
    [[nodiscard]] const std::vector<int>& SelectedIds() const noexcept { return selected_ids_; }

    // Mapeia IDs selecionados para índices atuais no Canvas em ordem crescente (0 = base, N-1 = topo).
    [[nodiscard]] std::vector<size_t> SelectedIndicesAscending(const Canvas& canvas) const;

private:
    std::vector<int> selected_ids_;
    int anchor_id_ = 0;

    void AddUnique(int layer_id) noexcept;
};

} // namespace Draw
