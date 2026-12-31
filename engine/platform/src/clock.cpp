#include "brezel/platform/clock.hpp"

#include <algorithm>

namespace brezel {

FrameClock::FrameClock(double max_step_seconds)
    : start_(Clock::now()), last_(start_), max_step_(max_step_seconds) {}

double FrameClock::tick() {
    const auto now = Clock::now();
    const double step = std::chrono::duration<double>(now - last_).count();
    last_ = now;
    return std::min(step, max_step_);
}

double FrameClock::total_seconds() const {
    return std::chrono::duration<double>(Clock::now() - start_).count();
}

} // namespace brezel
