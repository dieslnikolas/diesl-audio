#include "shared/tests/AllocationCounter.h"

#include <cstdlib>
#include <new>

namespace test
{
thread_local bool countAllocations = false;
std::atomic<int> allocations { 0 };
} // namespace test

void* operator new (std::size_t size)
{
    if (test::countAllocations)
        test::allocations.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (size > 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t size) { return operator new (size); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
