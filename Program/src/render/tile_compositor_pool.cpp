#include "tile_compositor_pool.hpp"

namespace Draw {

TileCompositorPool::TileCompositorPool(size_t worker_count)
    : worker_count_(worker_count == 0 ? 1 : worker_count) {
    affine_items_.resize(worker_count_);
    threads_.reserve(worker_count_);
    for (size_t i = 0; i < worker_count_; ++i) {
        threads_.emplace_back(&TileCompositorPool::WorkerLoop, this, i);
    }
}

TileCompositorPool::~TileCompositorPool() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    work_cv_.notify_all();
    for (auto& t : threads_) {
        if (t.joinable()) {
            t.join();
        }
    }
}

void TileCompositorPool::WorkerLoop(size_t worker_index) {
    uint64_t seen_generation = 0;

    for (;;) {
        const std::function<void(size_t, size_t)>* task = nullptr;
        size_t item_count = 0;
        bool affine = false;

        {
            std::unique_lock<std::mutex> lock(mutex_);
            work_cv_.wait(lock, [this, &seen_generation] {
                return stopping_ || generation_ != seen_generation;
            });
            if (stopping_) {
                return;
            }
            seen_generation = generation_;
            task = task_;
            item_count = item_count_;
            affine = affine_mode_;
        }

        if (task && item_count > 0) {
            if (affine) {
                // Afinidade: o trabalhador percorre apenas a própria partição.
                // Sem contador global disputado, e o mesmo ladrilho volta
                // sempre para o mesmo trabalhador entre chamadas, mantendo o
                // cache de projeção privado quente.
                for (size_t index : affine_items_[worker_index]) {
                    (*task)(worker_index, index);
                }
            } else {
                while (true) {
                    const size_t index = next_item_.fetch_add(1, std::memory_order_relaxed);
                    if (index >= item_count) {
                        break;
                    }
                    (*task)(worker_index, index);
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++completed_workers_;
            if (completed_workers_ == worker_count_) {
                done_cv_.notify_one();
            }
        }
    }
}

void TileCompositorPool::Dispatch(const std::function<void(size_t, size_t)>& task) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        task_ = &task;
        completed_workers_ = 0;
        ++generation_;
    }
    work_cv_.notify_all();

    {
        std::unique_lock<std::mutex> lock(mutex_);
        done_cv_.wait(lock, [this] { return completed_workers_ == worker_count_; });
        task_ = nullptr;
        item_count_ = 0;
    }
}

void TileCompositorPool::Run(size_t item_count, const std::function<void(size_t, size_t)>& task) {
    if (item_count == 0) {
        return;
    }
    if (worker_count_ == 1) {
        for (size_t i = 0; i < item_count; ++i) {
            task(0, i);
        }
        return;
    }
    if (item_count <= kInlineItemCount) {
        task(0, 0);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        item_count_ = item_count;
        affine_mode_ = false;
        for (auto& list : affine_items_) {
            list.clear();
        }
        next_item_.store(0, std::memory_order_relaxed);
    }
    Dispatch(task);
}

void TileCompositorPool::RunAffine(size_t item_count,
                                   const std::function<size_t(size_t)>& owner_of_item,
                                   const std::function<void(size_t, size_t)>& task) {
    if (item_count == 0) {
        return;
    }
    if (worker_count_ == 1) {
        for (size_t i = 0; i < item_count; ++i) {
            task(0, i);
        }
        return;
    }
    if (item_count <= kInlineItemCount) {
        // Com o índice do dono: o ladrilho continua usando o cache de projeção do trabalhador dele.
        task(owner_of_item(0) % worker_count_, 0);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        item_count_ = item_count;
        affine_mode_ = true;
        for (auto& list : affine_items_) {
            list.clear();
        }
        for (size_t i = 0; i < item_count; ++i) {
            const size_t worker = owner_of_item(i) % worker_count_;
            affine_items_[worker].push_back(i);
        }
    }
    Dispatch(task);
}

} // namespace Draw
