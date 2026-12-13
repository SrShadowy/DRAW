#include "tile_compositor_pool.hpp"

namespace Draw {

TileCompositorPool::TileCompositorPool(size_t worker_count)
    : worker_count_(worker_count == 0 ? 1 : worker_count) {
    affine_items_.resize(worker_count_);
    affine_next_ = std::make_unique<std::atomic<size_t>[]>(worker_count_);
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
                // Afinidade com roubo: primeiro a própria partição, depois as dos outros, a
                // partir do vizinho. Ninguém fica parado enquanto houver item.
                for (size_t step = 0; step < worker_count_; ++step) {
                    DrainPartition((worker_index + step) % worker_count_, worker_index, *task);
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

void TileCompositorPool::DrainPartition(size_t partition,
                                        size_t worker_index,
                                        const std::function<void(size_t, size_t)>& task) {
    const std::vector<size_t>& items = affine_items_[partition];
    for (;;) {
        const size_t position = affine_next_[partition].fetch_add(1, std::memory_order_relaxed);
        if (position >= items.size()) {
            return;
        }
        task(worker_index, items[position]);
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
        for (size_t worker = 0; worker < worker_count_; ++worker) {
            affine_next_[worker].store(0, std::memory_order_relaxed);
        }
    }
    Dispatch(task);
}

} // namespace Draw
