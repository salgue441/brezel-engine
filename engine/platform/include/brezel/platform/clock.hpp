#pragma once

#include <chrono>

namespace brezel {

// Measures frame time. tick() returns seconds since the previous tick, clamped so a long stall
// (debugger break, window drag) does not become one enormous simulation step.
class FrameClock {
public:
    explicit FrameClock(double max_step_seconds = 0.1);

    double tick();
    double total_seconds() const;

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start_;
    Clock::time_point last_;
    double max_step_;
};

} // namespace brezel
