#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <atomic>
#include <cstddef>

namespace Draw {

// Pool persistente de trabalhadores para composição paralela de ladrilhos (ROADMAP F3).
//
// Contrato:
//  - `Run(item_count, task)` invoca `task(worker_index, item_index)` para todo
//    `item_index` em [0, item_count) e só retorna quando todos terminaram.
//  - Cada trabalhador possui um `worker_index` fixo em [0, WorkerCount()).
//    Quem chama usa esse índice para escolher buffers e cache privados, evitando
//    qualquer estado compartilhado mutável durante a composição.
//  - A distribuição de itens entre trabalhadores é dinâmica; como cada item é
//    independente, a saída é determinística independentemente da escala.
//  - `Run` não é reentrante e deve ser chamado de uma única thread (a de UI).
class TileCompositorPool {
public:
    explicit TileCompositorPool(size_t worker_count);
    ~TileCompositorPool();

    TileCompositorPool(const TileCompositorPool&) = delete;
    TileCompositorPool& operator=(const TileCompositorPool&) = delete;

    [[nodiscard]] size_t WorkerCount() const noexcept { return worker_count_; }

    void Run(size_t item_count, const std::function<void(size_t, size_t)>& task);

    // Variante com afinidade: o item `i` pertence ao trabalhador `owner_of_item(i) % WorkerCount()`,
    // que começa pelos próprios itens. Quem termina os seus ajuda nos dos outros (roubo de trabalho):
    // a partição por dono é desigual (medido no pincel de 5000 px: o trabalhador mais carregado
    // levava quase o dobro da média, e é ele que define o tempo da chamada). Por isso o
    // `worker_index` que a tarefa recebe é o de QUEM EXECUTA, não o do dono: serve para escolher
    // buffers, não para dizer de quem é o item. Cada item roda exatamente uma vez.
    void RunAffine(size_t item_count,
                   const std::function<size_t(size_t)>& owner_of_item,
                   const std::function<void(size_t, size_t)>& task);
private:
    // Um item só roda em quem chamou: acordar os trabalhadores custa mais que compor um ladrilho (o
    // caso do traço, que suja um ladrilho por evento). Os trabalhadores estão parados nessa hora, então
    // usar o índice de um deles não disputa os buffers nem o cache dele.
    static constexpr size_t kInlineItemCount = 1;

    void WorkerLoop(size_t worker_index);

    // Executa a tarefa dos itens já particionados por trabalhador.
    void Dispatch(const std::function<void(size_t, size_t)>& task);

    size_t worker_count_ = 1;

    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::condition_variable work_cv_;
    std::condition_variable done_cv_;

    const std::function<void(size_t, size_t)>* task_ = nullptr;
    size_t item_count_ = 0;
    size_t completed_workers_ = 0;
    uint64_t generation_ = 0;
    bool stopping_ = false;
    bool affine_mode_ = false;
    std::atomic<size_t> next_item_{0};

    // Esvazia a partição `partition` (a própria ou a de outro trabalhador), um item por vez.
    void DrainPartition(size_t partition, size_t worker_index, const std::function<void(size_t, size_t)>& task);

    // Partição do modo afinidade: `affine_items_[w]` são os itens do trabalhador w e
    // `affine_next_[w]` é o próximo item ainda não pego dessa partição.
    std::vector<std::vector<size_t>> affine_items_;
    std::unique_ptr<std::atomic<size_t>[]> affine_next_;
};

} // namespace Draw
