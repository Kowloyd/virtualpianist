#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"
#include "TestSupport.h"
#include <cstdlib>
#include <new>

#if defined(__GNUC__) && !defined(__clang__)
// GCC does not see that both replacements below use malloc and free.
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

// Counts heap use on a thread while an AllocationProbe is active there.
namespace { thread_local int probeDepth = 0; thread_local int heapCalls = 0; }
AllocationProbe::AllocationProbe() { ++probeDepth; heapCalls = 0; }
AllocationProbe::~AllocationProbe() { --probeDepth; }
int AllocationProbe::count() const { return heapCalls; }

void* operator new(std::size_t n) {
    if (probeDepth > 0) ++heapCalls;
    if (void* p = std::malloc(n > 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    if (probeDepth > 0) ++heapCalls;
    return std::malloc(n > 0 ? n : 1);
}
void operator delete(void* p) noexcept { if (probeDepth > 0 && p != nullptr) ++heapCalls; std::free(p); }
void operator delete(void* p, std::size_t) noexcept { if (probeDepth > 0 && p != nullptr) ++heapCalls; std::free(p); }
