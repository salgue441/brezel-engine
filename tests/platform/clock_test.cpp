#include "brezel/platform/clock.hpp"

#include <doctest/doctest.h>

#include <thread>

TEST_CASE("frame clock measures elapsed time") {
    brezel::FrameClock clock;
    clock.tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const double dt = clock.tick();
    CHECK(dt >= 0.015);
    CHECK(dt < 0.1);
}

TEST_CASE("frame clock clamps long stalls") {
    brezel::FrameClock clock(0.01);
    clock.tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(clock.tick() == doctest::Approx(0.01));
}
