#include "core/common/PreciseSleep.h"
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace va {

#ifdef _WIN32
// Exists from Windows 10, version 1803. On older systems the timer is null and the standard sleep is used.
PreciseSleeper::PreciseSleeper() : timer_(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) {}
PreciseSleeper::~PreciseSleeper() { if (timer_ != nullptr) CloseHandle(timer_); }
#else
PreciseSleeper::PreciseSleeper() = default;
PreciseSleeper::~PreciseSleeper() = default;
#endif

void PreciseSleeper::sleepFor(std::chrono::nanoseconds time) {
    if (time.count() <= 0) return;
#ifdef _WIN32
    if (timer_ != nullptr) {
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>((time.count() + 99) / 100); // Negative: from now, in 100 ns.
        if (SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE) && WaitForSingleObject(timer_, INFINITE) == WAIT_OBJECT_0) return;
    }
#endif
    std::this_thread::sleep_for(time);
}

} // namespace va
