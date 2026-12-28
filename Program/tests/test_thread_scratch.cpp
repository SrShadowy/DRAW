// O rascunho por thread (ThreadScratch): cada thread tem o seu, ele dura entre chamadas e é destruído
// inteiro, uma vez só, quando a thread termina.
#undef NDEBUG
#include "../src/core/base/thread_scratch.hpp"

#include <atomic>
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>

namespace {

constexpr int kThreads = 8;
constexpr int kRounds = 25;
constexpr size_t kItems = 5000;

std::atomic<int> created{0};
std::atomic<int> destroyed_whole{0};

struct Tracked {
    std::vector<int> items;
    const Tracked* self = this;
    Tracked() { ++created; }
    ~Tracked() {
        if (self == this && items.size() == kItems && items.front() == items.back()) {
            ++destroyed_whole;
        }
    }
};

Tracked& Scratch() {
    static Draw::ThreadScratch<Tracked> scratch;
    return scratch.Get();
}

} // namespace

int main(int, char**) {
    for (int round = 0; round < kRounds; ++round) {
        std::vector<std::thread> threads;
        for (int id = 0; id < kThreads; ++id) {
            threads.emplace_back([id]() {
                Tracked& mine = Scratch();
                assert(mine.items.empty());
                mine.items.assign(kItems, id);
                std::this_thread::yield();
                assert(&Scratch() == &mine && mine.items.front() == id);
            });
        }
        for (std::thread& thread : threads) {
            thread.join();
        }
    }
    assert(created == kThreads * kRounds);
    assert(destroyed_whole == created);
    std::puts("ThreadScratch: ok");
    return 0;
}
