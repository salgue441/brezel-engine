#pragma once

#include <source_location>

namespace brezel::detail {

// Logs the failure, then breaks into the debugger (if attached) and aborts.
[[noreturn]] void assertion_failed(const char* expr, const char* message, std::source_location where);

} // namespace brezel::detail

// BREZEL_VERIFY is always checked. BREZEL_ASSERT is compiled out of release builds.
// An optional string literal can follow the condition: BREZEL_ASSERT(x > 0, "x must be positive").
#define BREZEL_VERIFY(expr, ...)                                                                             \
    do {                                                                                                     \
        if (!(expr)) [[unlikely]]                                                                            \
            ::brezel::detail::assertion_failed(#expr, "" __VA_ARGS__, std::source_location::current());      \
    } while (false)

#ifdef NDEBUG
#define BREZEL_ASSERT(expr, ...) ((void)0)
#else
#define BREZEL_ASSERT(expr, ...) BREZEL_VERIFY(expr, __VA_ARGS__)
#endif
