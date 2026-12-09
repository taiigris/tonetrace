// Replacement operator new/delete for the allocation counter where there is no malloc_logger (Windows, Linux).
#ifndef __APPLE__
#include <cstdlib>
#include <new>

#include "AllocCounter.h"

void* operator new(std::size_t size) {
    tt::AllocCounter::note();
    if (void* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    tt::AllocCounter::note();
    return std::malloc(size ? size : 1);
}
void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept { return ::operator new(size, tag); }
void operator delete(void* p) noexcept {
    if (p) tt::AllocCounter::note();
    std::free(p);
}
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
#endif
