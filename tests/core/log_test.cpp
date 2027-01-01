#include "brezel/core/log.hpp"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using brezel::LogLevel;

TEST_CASE("log level filter can be changed and restored") {
    const LogLevel before = brezel::log_level();
    brezel::set_log_level(LogLevel::error);
    CHECK(brezel::log_level() == LogLevel::error);
    brezel::set_log_level(before);
    CHECK(brezel::log_level() == before);
}

namespace {
struct Captured {
    std::vector<std::string> lines;
};
void capture(LogLevel level, std::string_view category, std::string_view message, void* user) {
    static_cast<Captured*>(user)->lines.push_back(std::to_string(static_cast<int>(level)) + "|" + std::string(category) +
                                                  "|" + std::string(message));
}
} // namespace

TEST_CASE("a log sink receives lines that pass the filter, until it is removed") {
    const LogLevel before = brezel::log_level();
    brezel::set_log_level(LogLevel::info);
    Captured captured;
    brezel::set_log_sink(capture, &captured);

    BREZEL_WARN("scene", "lost {} things", 3);
    BREZEL_TRACE("scene", "filtered out");
    REQUIRE(captured.lines.size() == 1);
    CHECK(captured.lines[0] == std::to_string(static_cast<int>(LogLevel::warn)) + "|scene|lost 3 things");

    brezel::set_log_sink(nullptr, nullptr);
    BREZEL_WARN("scene", "after removal");
    CHECK(captured.lines.size() == 1);
    brezel::set_log_level(before);
}

TEST_CASE("logging below the minimum level is a harmless no-op") {
    const LogLevel before = brezel::log_level();
    brezel::set_log_level(LogLevel::error);
    BREZEL_INFO("test", "this must not print {}", 42);
    brezel::set_log_level(before);
    CHECK(brezel::log_level() == before);
}
