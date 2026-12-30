#pragma once
/// \file PreciseSleep.h  Short, dependable waits.
#include <chrono>

namespace va {

/// Waits to about a millisecond on every system. The standard sleep on Windows can take 15 ms when 1 ms was asked,
/// which would be heard as uneven notes on an external piano. Use one object per thread.
class PreciseSleeper {
public:
    PreciseSleeper();
    ~PreciseSleeper();
    PreciseSleeper(const PreciseSleeper&) = delete;
    PreciseSleeper& operator=(const PreciseSleeper&) = delete;
    void sleepFor(std::chrono::nanoseconds time);
    void sleepUntil(std::chrono::steady_clock::time_point t) { sleepFor(t - std::chrono::steady_clock::now()); }

private:
    void* timer_ = nullptr; // Windows only.
};

} // namespace va
