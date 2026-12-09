// Zero-filled array backed by anonymous mmap (Windows: VirtualAlloc): the OS gives a page physical memory only when it
// is first touched, so a buffer sized for the maximum recording length costs memory in proportion to what was actually
// recorded (and munmap/VirtualFree gives it back at once; calloc would memset a recycled block and commit all of it).
#pragma once
#include <cstddef>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#include <memory>
#include <new>

namespace ttr {

template <class T>
class LazyArray {
public:
    LazyArray() = default;
    LazyArray(const LazyArray&) = delete;
    LazyArray& operator=(const LazyArray&) = delete;

    // Not real-time safe. Discards the old content; throws std::bad_alloc when the memory is not available.
    // The old storage stays valid for everyone who still holds share() of it (UI frames that are being drawn).
    void assign(size_t count) {
        ptr_.reset();
        size_ = 0;
        if (count == 0) return;
        const size_t bytes = count * sizeof(T);
#ifdef _WIN32
        void* raw = VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);  // demand-zero pages
        if (!raw) throw std::bad_alloc();
        ptr_ = std::shared_ptr<T>(static_cast<T*>(raw), [](T* p) { VirtualFree(p, 0, MEM_RELEASE); });
#else
        void* raw = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
        if (raw == MAP_FAILED) throw std::bad_alloc();
        ptr_ = std::shared_ptr<T>(static_cast<T*>(raw), [bytes](T* p) { munmap(p, bytes); });
#endif
        size_ = count;
    }
    // Keeps the current storage alive (type-erased); empty when nothing is allocated.
    std::shared_ptr<const void> share() const { return ptr_; }
    T* data() { return ptr_.get(); }
    const T* data() const { return ptr_.get(); }
    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    T& operator[](size_t i) { return ptr_.get()[i]; }
    const T& operator[](size_t i) const { return ptr_.get()[i]; }

private:
    std::shared_ptr<T> ptr_;
    size_t size_ = 0;
};

}  // namespace ttr
