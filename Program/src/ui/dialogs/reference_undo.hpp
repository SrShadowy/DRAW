#pragma once

#include "reference_board.hpp"
#include <utility>
#include <vector>

namespace Draw {

// Desfazer só do quadro de referências, à parte do histórico do desenho. Cada passo é o quadro
// inteiro: os lugares são poucos bytes e os pixels das imagens são os mesmos, não uma cópia.
class ReferenceUndo {
public:
    static constexpr size_t kMaxSteps = 40;

    // Chamar ANTES da mudança, com o quadro como está.
    void Keep(const ReferenceBoard& board) {
        ahead_.clear();
        behind_.push_back(board);
        if (behind_.size() > kMaxSteps) {
            behind_.erase(behind_.begin());
        }
    }
    bool Undo(ReferenceBoard& board) { return Step(behind_, ahead_, board); }
    bool Redo(ReferenceBoard& board) { return Step(ahead_, behind_, board); }
    void Clear() {
        behind_.clear();
        ahead_.clear();
    }
    [[nodiscard]] bool CanUndo() const noexcept { return !behind_.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !ahead_.empty(); }

private:
    static bool Step(std::vector<ReferenceBoard>& from, std::vector<ReferenceBoard>& to, ReferenceBoard& board) {
        if (from.empty()) {
            return false;
        }
        to.push_back(std::exchange(board, std::move(from.back())));
        from.pop_back();
        return true;
    }

    std::vector<ReferenceBoard> behind_;
    std::vector<ReferenceBoard> ahead_;
};

} // namespace Draw
