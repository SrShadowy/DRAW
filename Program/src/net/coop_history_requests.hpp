#pragma once

// F14 — os Ctrl+Z e Ctrl+Y do convidado que ainda não podem sair. O pedido ao Host leva o seq do
// commit, e um gesto recém-pintado só ganha o dele na confirmação, uma ida e volta depois. Cada
// pedido escolhe o gesto NA HORA da tecla e espera por ele aqui; antes disto, o Ctrl+Z logo depois
// de pintar pegava o gesto anterior.

#include "coop_undo_units.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <utility>

namespace Draw::Coop {

class CoopHistoryRequests {
public:
    enum class Kind { Undo, Redo };
    struct Ready {
        Kind kind = Kind::Undo;
        CoopUndoUnits::Unit unit;
    };
    // Um UNDO_REQUEST que já saiu: de que gesto ele é, para devolver o passo se for recusado.
    struct Sent {
        uint64_t group = 0;
        uint64_t seq = 0;
        CoopUndoUnits::Step step;
    };

    // `own` = a fila de onde o pedido tira (desfazer: os meus feitos; refazer: os meus desfeitos).
    // false = não há gesto para ele.
    bool Ask(Kind kind, const CoopUndoUnits& own) {
        if (!waiting_.empty() && kind_ != kind) {
            waiting_.pop_back();   // Ctrl+Z e Ctrl+Y antes de sair: um anula o outro
            return true;
        }
        const uint64_t group = own.Newest(waiting_);
        if (group == 0) {
            return false;
        }
        kind_ = kind;
        waiting_.push_back(group);
        return true;
    }

    // O próximo que já pode sair. Na ordem das teclas: enquanto o primeiro espera, os outros também.
    std::optional<Ready> TakeReady(CoopUndoUnits& undo, CoopUndoUnits& redo) {
        CoopUndoUnits& own = kind_ == Kind::Undo ? undo : redo;
        while (!waiting_.empty() && own.Settled(waiting_.front())) {
            std::optional<CoopUndoUnits::Unit> unit = own.Take(waiting_.front());
            waiting_.pop_front();
            if (unit) {
                return Ready{kind_, std::move(*unit)};
            }
            // O gesto foi recusado ou não mudou nada: não há o que desfazer, e o de trás não paga por ele.
        }
        return std::nullopt;
    }

    [[nodiscard]] bool Waiting(Kind kind) const noexcept { return kind_ == kind && !waiting_.empty(); }
    [[nodiscard]] const std::deque<uint64_t>& Groups() const noexcept { return waiting_; }
    void DropWaiting() { waiting_.clear(); }

    void RememberSent(uint32_t client_ref, Sent sent) { sent_[client_ref] = std::move(sent); }
    [[nodiscard]] bool AwaitingReply() const noexcept { return !sent_.empty(); }
    // A resposta do Host chegou (commit ou recusa).
    std::optional<Sent> TakeSent(uint32_t client_ref) {
        const auto it = sent_.find(client_ref);
        if (it == sent_.end()) {
            return std::nullopt;
        }
        Sent sent = std::move(it->second);
        sent_.erase(it);
        return sent;
    }

private:
    Kind kind_ = Kind::Undo;          // todos os que esperam são do mesmo tipo (ver Ask)
    std::deque<uint64_t> waiting_;    // o gesto de cada tecla
    std::map<uint32_t, Sent> sent_;
};

} // namespace Draw::Coop
