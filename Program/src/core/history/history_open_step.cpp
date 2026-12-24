// F36a — passo em aberto: toques seguidos de seta (camada ou contorno da seleção) são um passo só de
// desfazer. Sem isso, segurar a seta empurrava a pintura para fora do histórico.

#include "history_manager.hpp"
#include <utility>

namespace Draw {

const HistoryItem* HistoryManager::OpenLast() const noexcept {
    // Refazer pendente, gesto em lote ou sessão aberta (liquify): o próximo passo é outro.
    if (undo_stack_.empty() || !redo_stack_.empty() || batch_depth_ > 0 || before_change_) {
        return nullptr;
    }
    const HistoryItem& last = undo_stack_.back();
    if (!last.open_until || std::chrono::steady_clock::now() > *last.open_until) {
        return nullptr;
    }
    return &last;
}

void HistoryManager::KeepLastOpen() {
    if (!undo_stack_.empty()) {
        undo_stack_.back().open_until = std::chrono::steady_clock::now() + kOpenStepWindow;
    }
}

std::optional<HistoryItem> HistoryManager::TakeOpenLast() {
    if (!OpenLast()) {
        return std::nullopt;
    }
    HistoryItem item = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    const size_t bytes = item.Bytes();
    current_bytes_ = (current_bytes_ > bytes) ? (current_bytes_ - bytes) : 0;
    return item;
}

} // namespace Draw
