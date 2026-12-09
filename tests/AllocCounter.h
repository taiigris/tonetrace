// Counts allocations made by one registered thread (the "audio thread" of a test).
// macOS: every malloc-family call, via libmalloc's malloc_logger hook. Elsewhere: every C++ operator new/delete, via the
// replacement operators in AllocCounterNew.cpp (the kernel's audio path allocates through new, if at all).
#pragma once
#include <atomic>
#include <cstdint>
#include <thread>

#ifdef __APPLE__
extern "C" {
typedef void(malloc_logger_t)(uint32_t type, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3, uintptr_t result, uint32_t num_hot_frames_to_skip);
extern malloc_logger_t* malloc_logger;
}
#endif

namespace tt {

class AllocCounter {
public:
    // Counts every allocation, reallocation and free made by the calling thread until stop().
    static void start() {
        count_.store(0);
        thread_.store(std::this_thread::get_id());
        active_.store(true);
#ifdef __APPLE__
        malloc_logger = &AllocCounter::hook;
#endif
    }
    static long stop() {
        active_.store(false);
#ifdef __APPLE__
        malloc_logger = nullptr;
#endif
        return count_.load();
    }
    // Called by the allocation hooks.
    static void note() {
        if (active_.load(std::memory_order_relaxed) && std::this_thread::get_id() == thread_.load(std::memory_order_relaxed))
            count_.fetch_add(1, std::memory_order_relaxed);
    }

private:
#ifdef __APPLE__
    static void hook(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t) { note(); }
#endif
    static inline std::atomic<long> count_{0};
    static inline std::atomic<std::thread::id> thread_{};
    static inline std::atomic<bool> active_{false};
};

}  // namespace tt
