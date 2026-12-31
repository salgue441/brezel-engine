#include "brezel/core/log.hpp"

#include <atomic>
#include <cstdio>

namespace brezel {

namespace {
std::atomic<LogLevel> g_minimum{LogLevel::info};

const char* name_of(LogLevel level) {
    switch (level) {
    case LogLevel::trace: return "trace";
    case LogLevel::info: return "info";
    case LogLevel::warn: return "warn";
    case LogLevel::error: return "error";
    }
    return "?";
}
} // namespace

void set_log_level(LogLevel minimum) { g_minimum.store(minimum, std::memory_order_relaxed); }
LogLevel log_level() { return g_minimum.load(std::memory_order_relaxed); }

void log_write(LogLevel level, std::string_view category, std::string_view message) {
    // One fprintf call per line keeps lines from interleaving between threads.
    std::fprintf(stderr, "[%s] [%.*s] %.*s\n", name_of(level), static_cast<int>(category.size()),
                 category.data(), static_cast<int>(message.size()), message.data());
}

} // namespace brezel
