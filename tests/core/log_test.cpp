#include "brezel/core/log.hpp"

#include <doctest/doctest.h>

using brezel::LogLevel;

TEST_CASE("log level filter can be changed and restored") {
    const LogLevel before = brezel::log_level();
    brezel::set_log_level(LogLevel::error);
    CHECK(brezel::log_level() == LogLevel::error);
    brezel::set_log_level(before);
    CHECK(brezel::log_level() == before);
}

TEST_CASE("logging below the minimum level is a harmless no-op") {
    const LogLevel before = brezel::log_level();
    brezel::set_log_level(LogLevel::error);
    BREZEL_INFO("test", "this must not print {}", 42);
    brezel::set_log_level(before);
    CHECK(brezel::log_level() == before);
}
