// A reserva de emergência: solta uma vez, atende todas as threads que falharam juntas e volta.
#include "../src/core/base/memory_reserve.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include <atomic>
#include <cassert>
#include <iostream>
#include <thread>
#include <vector>

using namespace Draw;

namespace {

void TestReleaseAndArm() {
    assert(MemoryReserve::Arm());
    assert(!MemoryReserve::IsSpent());
    assert(MemoryReserve::Release());
    assert(MemoryReserve::IsSpent());
    assert(!MemoryReserve::Release());   // já aproveitada por esta thread
    assert(MemoryReserve::Arm());
    assert(!MemoryReserve::IsSpent());
}

void TestThreadsThatFailTogetherAllRetry() {
    constexpr int kThreads = 4;
    std::atomic<int> retries{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&retries]() {
            if (MemoryReserve::Release()) {
                ++retries;
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    assert(retries == kThreads);
    assert(MemoryReserve::Arm());
}

void TestHistoryGivesMemoryBack() {
    constexpr int kSteps = 6;
    Canvas canvas(512, 512, 300.0);
    HistoryManager history;
    for (int i = 0; i < kSteps; ++i) {
        history.RecordOpacity(canvas.ActiveLayer()->Id(), 1.0f, 0.5f);
    }
    assert(history.Undo(canvas) && history.CanRedo());
    const size_t before = history.CurrentMemoryBytes();
    history.ReleaseMemory(before / 2);
    assert(!history.CanRedo());
    assert(history.UndoSteps() < static_cast<size_t>(kSteps - 1));
    assert(history.CurrentMemoryBytes() <= before / 2);
    history.ReleaseMemory(0);
    assert(history.UndoSteps() == 1);   // o último passo fica
    assert(history.DroppedOldSteps());
    assert(history.MaxMemoryBytes() > 0);   // o teto de sempre não mudou
}

} // namespace

int main(int, char**) {
    TestReleaseAndArm();
    TestThreadsThatFailTogetherAllRetry();
    TestHistoryGivesMemoryBack();
    std::cout << "MemoryReserve: todos os testes passaram." << std::endl;
    return 0;
}
