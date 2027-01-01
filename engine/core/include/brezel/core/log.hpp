#pragma once

#include <format>
#include <string_view>
#include <utility>

namespace brezel {

enum class LogLevel { trace, info, warn, error };

// Writes one line to stderr: "[level] [category] message".
void log_write(LogLevel level, std::string_view category, std::string_view message);

// An extra destination for log lines (the editor console). Called for every line that passes the level filter, from
// whichever thread logged, one call at a time. It must not log. Pass nullptr to remove it; once that returns, the
// sink is no longer running.
using LogSink = void (*)(LogLevel level, std::string_view category, std::string_view message, void* user);
void set_log_sink(LogSink sink, void* user);

void set_log_level(LogLevel minimum);
LogLevel log_level();

template <class... Args>
void log(LogLevel level, std::string_view category, std::format_string<Args...> fmt, Args&&... args) {
    if (level < log_level()) return;
    log_write(level, category, std::format(fmt, std::forward<Args>(args)...));
}

} // namespace brezel

#define BREZEL_TRACE(category, ...) ::brezel::log(::brezel::LogLevel::trace, category, __VA_ARGS__)
#define BREZEL_INFO(category, ...) ::brezel::log(::brezel::LogLevel::info, category, __VA_ARGS__)
#define BREZEL_WARN(category, ...) ::brezel::log(::brezel::LogLevel::warn, category, __VA_ARGS__)
#define BREZEL_ERROR(category, ...) ::brezel::log(::brezel::LogLevel::error, category, __VA_ARGS__)
