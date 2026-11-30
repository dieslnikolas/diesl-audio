#pragma once

#include <atomic>

namespace test
{

// Counts heap allocations on the thread that turns countAllocations on, for the "no allocation in processBlock"
// checks. The test binary replaces the global operator new once (AllocationCounter.cpp); every other allocation
// passes straight through to malloc.
extern thread_local bool countAllocations;
extern std::atomic<int> allocations;

} // namespace test
