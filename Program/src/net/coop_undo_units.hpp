#pragma once

// F39d — desfazer cooperativo por GESTO. Um gesto em várias camadas (mover ou Ctrl+T em grupo) chega
// ao Host como um delta por camada, e cada delta vira um commit com seu seq. Esta fila junta os seqs
// do mesmo gesto num passo só: o Ctrl+Z pede o desfazer de todos eles de uma vez. Só o lado de quem
// fez o gesto agrupa; o protocolo não muda (cada UNDO_REQUEST continua apontando um seq).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Draw::Coop {

class CoopUndoUnits {
public:
    // Antes de enviar o pedido `client_ref`: `join_previous` = faz parte do mesmo gesto do pedido
    // marcado antes (a segunda camada em diante). `name` e `layer_id` são para o painel de histórico;
    // valem os do primeiro pedido do gesto.
    void Tag(uint32_t client_ref, bool join_previous, std::string name = {}, int32_t layer_id = -1) {
        if (ref_groups_.size() >= kMaxTaggedRefs) {
            ref_groups_.clear();   // pedidos recusados nunca voltam; não deixa a tabela crescer
        }
        const uint64_t group = (join_previous && last_tag_group_ != 0) ? last_tag_group_ : ++next_group_;
        last_tag_group_ = group;
        ref_groups_[client_ref] = Request{group, std::move(name), layer_id};
    }

    // Commit confirmado do pedido `client_ref` (não marcado = um gesto só dele).
    void Add(uint32_t client_ref, uint64_t seq) {
        Request request;
        const auto it = ref_groups_.find(client_ref);
        if (it != ref_groups_.end()) {
            request = std::move(it->second);
            ref_groups_.erase(it);
        } else {
            request.group = ++next_group_;
        }
        Push(std::move(request), seq);
    }

    // Quem aplica na hora (o Host): `join_previous` = mesmo gesto do commit anterior.
    void AddDirect(uint64_t seq, bool join_previous, std::string name = {}, int32_t layer_id = -1) {
        const uint64_t group = (join_previous && !units_.empty()) ? units_.back().group : ++next_group_;
        Push(Request{group, std::move(name), layer_id}, seq);
    }

    [[nodiscard]] bool Empty() const noexcept { return units_.empty(); }

    // Há um último gesto e todos os commits dele já foram confirmados? Um gesto em várias camadas
    // chega commit a commit: desfazer com só parte deles confirmada tiraria meio gesto.
    [[nodiscard]] bool LastComplete() const noexcept {
        return !units_.empty() && Settled(units_.back().group);
    }

    // Nenhum pedido deste gesto espera resposta do Host.
    [[nodiscard]] bool Settled(uint64_t group) const noexcept {
        return std::none_of(ref_groups_.begin(), ref_groups_.end(),
                            [group](const auto& entry) { return entry.second.group == group; });
    }

    // O gesto mais novo, confirmado ou ainda a caminho, fora os de `taken`. 0 = nenhum.
    [[nodiscard]] uint64_t Newest(const std::deque<uint64_t>& taken) const {
        uint64_t newest = 0;
        for (const auto& [group, step] : StepsByGroup(taken)) {
            newest = group;
        }
        return newest;
    }
    [[nodiscard]] bool HasNewerThan(uint64_t group) const { return Newest({}) > group; }

    // O pedido `client_ref` foi recusado: o commit dele não vem, e o gesto não espera por ele.
    void Forget(uint32_t client_ref) { ref_groups_.erase(client_ref); }

    // Um gesto da fila, como o painel de histórico o mostra.
    struct Step {
        std::string name;
        int32_t layer_id = -1;   // -1 = não se sabe
    };
    // Um gesto confirmado, por inteiro ou em parte.
    struct Unit {
        uint64_t group = 0;
        std::vector<uint64_t> seqs;
        Step step;
    };
    // Do mais antigo ao mais novo, com os que ainda esperam o Host, fora os de `taken`.
    [[nodiscard]] std::vector<Step> Steps(const std::deque<uint64_t>& taken = {}) const {
        std::vector<Step> steps;
        for (auto& [group, step] : StepsByGroup(taken)) {
            steps.push_back(std::move(step));
        }
        return steps;
    }
    [[nodiscard]] Step StepOf(uint64_t group) const {
        const auto steps = StepsByGroup({});
        const auto it = steps.find(group);
        return it == steps.end() ? Step{} : it->second;
    }
    [[nodiscard]] Step LastStep() const { return units_.empty() ? Step{} : units_.back().step; }

    // Tira o último gesto: os seqs do mais novo ao mais antigo (a ordem de desfazer).
    std::vector<uint64_t> PopLast() {
        if (units_.empty()) {
            return {};
        }
        std::vector<uint64_t> seqs(units_.back().seqs.rbegin(), units_.back().seqs.rend());
        units_.pop_back();
        return seqs;
    }

    // Tira o gesto `group`, com os seqs na ordem de desfazer. Nada = não há commit dele.
    std::optional<Unit> Take(uint64_t group) {
        const auto it = std::find_if(units_.begin(), units_.end(),
                                     [group](const Unit& unit) { return unit.group == group; });
        if (it == units_.end()) {
            return std::nullopt;
        }
        Unit unit = std::move(*it);
        units_.erase(it);
        std::reverse(unit.seqs.begin(), unit.seqs.end());
        return unit;
    }

    // Devolve ao lugar dele na fila um commit tirado por Take.
    void Restore(uint64_t group, uint64_t seq, const Step& step) {
        auto it = std::find_if(units_.begin(), units_.end(),
                               [group](const Unit& unit) { return unit.group >= group; });
        if (it == units_.end() || it->group != group) {
            it = units_.insert(it, Unit{group, {}, step});
        }
        it->seqs.insert(std::lower_bound(it->seqs.begin(), it->seqs.end(), seq), seq);
    }

private:
    static constexpr size_t kMaxUnits = 64;          // gestos desfazíveis guardados
    static constexpr size_t kMaxTaggedRefs = 1024;   // pedidos à espera do commit

    struct Request {
        uint64_t group = 0;
        std::string name;
        int32_t layer_id = -1;
    };

    // Os confirmados e os a caminho. O número do gesto cresce com a ordem em que foi feito.
    [[nodiscard]] std::map<uint64_t, Step> StepsByGroup(const std::deque<uint64_t>& taken) const {
        std::map<uint64_t, Step> steps;
        for (const Unit& unit : units_) {
            steps.emplace(unit.group, unit.step);
        }
        for (const auto& [client_ref, request] : ref_groups_) {
            Step& step = steps.try_emplace(request.group, Step{{}, request.layer_id}).first->second;
            if (step.name.empty()) {
                step.name = request.name;
            }
        }
        for (const uint64_t group : taken) {
            steps.erase(group);
        }
        return steps;
    }

    void Push(Request request, uint64_t seq) {
        const uint64_t group = request.group;
        if (!units_.empty() && units_.back().group == group) {
            units_.back().seqs.push_back(seq);
            return;
        }
        if (units_.size() >= kMaxUnits) {
            units_.pop_front();
        }
        units_.push_back(Unit{group, {seq}, Step{std::move(request.name), request.layer_id}});
    }

    std::deque<Unit> units_;
    std::unordered_map<uint32_t, Request> ref_groups_;
    uint64_t next_group_ = 0;
    uint64_t last_tag_group_ = 0;
};

// Meus passos na sala, para o painel de histórico. `done`: do mais antigo ao mais novo. `undone`: o
// último é o próximo a refazer.
struct SessionHistory {
    std::vector<CoopUndoUnits::Step> done;
    std::vector<CoopUndoUnits::Step> undone;
};

} // namespace Draw::Coop
