#include "background_save.hpp"
#include "../core/base/logger.hpp"

#include <algorithm>
#include <exception>
#include <system_error>

namespace Draw {

BackgroundSave& BackgroundSave::Shared() {
    static BackgroundSave shared;
    return shared;
}

BackgroundSave::~BackgroundSave() {
    Wait();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void BackgroundSave::Post(const std::string& path, std::function<void()> save) {
    std::unique_lock<std::mutex> lock(mutex_);
    const auto waiting = std::find_if(queue_.begin(), queue_.end(),
                                      [&path](const auto& entry) { return entry.first == path; });
    if (waiting != queue_.end()) {
        waiting->second = std::move(save);
        return;
    }
    queue_.emplace_back(path, std::move(save));
    if (running_) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();   // já saiu do laço (running_ falso): só falta recolher
    }
    running_ = true;
    try {
        worker_ = std::thread([this]() { Run(); });
    } catch (const std::system_error&) {
        lock.unlock();   // o sistema recusou a thread (falta de memória): grava aqui mesmo
        Run();
    }
}

void BackgroundSave::Run() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!queue_.empty()) {
        const auto [path, save] = std::move(queue_.front());
        queue_.erase(queue_.begin());
        lock.unlock();
        try {
            save();
        } catch (const std::exception& error) {
            LOG_ERROR("IO", "Falha ao gravar {}: {}", path, error.what());
        }
        lock.lock();
    }
    running_ = false;
    idle_.notify_all();
}

void BackgroundSave::Wait() {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [this]() { return !running_; });
}

} // namespace Draw
