#include "brezel/editor/console.hpp"

namespace brezel::editor {

Console::Console(usize capacity) : capacity_(capacity == 0 ? 1 : capacity) { set_log_sink(&Console::sink, this); }

Console::~Console() { set_log_sink(nullptr, nullptr); }

void Console::sink(LogLevel level, std::string_view category, std::string_view message, void* self) {
    auto& console = *static_cast<Console*>(self);
    std::lock_guard lock(console.mutex_);
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - console.start_;
    console.lines_.push_back({level, std::string(category), std::string(message), elapsed.count()});
    if (console.lines_.size() > console.capacity_) console.lines_.pop_front();
    ++console.revision_;
}

void Console::visit(const std::function<void(const ConsoleLine&)>& fn) const {
    std::lock_guard lock(mutex_);
    for (const auto& line : lines_) fn(line);
}

usize Console::size() const {
    std::lock_guard lock(mutex_);
    return lines_.size();
}

u64 Console::revision() const {
    std::lock_guard lock(mutex_);
    return revision_;
}

void Console::clear() {
    std::lock_guard lock(mutex_);
    lines_.clear();
    ++revision_;
}

} // namespace brezel::editor
