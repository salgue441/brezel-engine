#pragma once

#include "brezel/core/log.hpp"
#include "brezel/core/types.hpp"

#include <chrono>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

namespace brezel::editor {

struct ConsoleLine {
    LogLevel level = LogLevel::info;
    std::string category;
    std::string message;
    double seconds = 0.0; // since the console was created, like a kernel log
};

// Keeps the most recent log lines for the console panel. Creating one installs it as the log sink, so only one can
// exist at a time; destroying it removes the sink.
class Console {
public:
    explicit Console(usize capacity = 2000);
    ~Console();
    Console(const Console&) = delete;
    Console& operator=(const Console&) = delete;

    // Calls `fn` for each kept line, oldest first, while holding the lock. `fn` must not log.
    void visit(const std::function<void(const ConsoleLine&)>& fn) const;
    usize size() const;
    u64 revision() const; // grows with every new line or clear, so a panel can tell when to scroll
    void clear();

private:
    static void sink(LogLevel level, std::string_view category, std::string_view message, void* self);

    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    mutable std::mutex mutex_;
    std::deque<ConsoleLine> lines_;
    usize capacity_;
    u64 revision_ = 0;
};

} // namespace brezel::editor
